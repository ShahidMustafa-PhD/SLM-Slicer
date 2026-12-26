#include "ConfigParameterFormWidget.hpp"
#include "LaserScanStylesWidget.hpp"
#include "../theme/ThemeManager.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace MarcSLM {
namespace Presentation {

ConfigParameterFormWidget::ConfigParameterFormWidget(Mode mode, QWidget* parent)
    : QWidget(parent)
    , m_mode(mode)
{
    buildUi();
    refreshAllWidgetsFromState();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this](AppTheme) {
        refreshAllWidgetsFromState();
    });
}

void ConfigParameterFormWidget::buildUi() {
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(8);

    // Search & filter toolbar
    auto* filterBar = new QHBoxLayout();
    filterBar->setSpacing(10);

    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setPlaceholderText(tr("Search parameters by name, JSON key, or description..."));
    connect(m_searchEdit, &QLineEdit::textChanged, this, [this](const QString&) {
        applySearchFilter();
    });
    filterBar->addWidget(m_searchEdit, 1);

    if (m_mode == Mode::PerPart) {
        m_showOverriddenOnlyCheck = new QCheckBox(tr("Show Overridden Only"), this);
        m_showOverriddenOnlyCheck->setToolTip(tr("Display only parameters explicitly overridden on this part"));
        connect(m_showOverriddenOnlyCheck, &QCheckBox::toggled, this, [this](bool) {
            applySearchFilter();
        });
        filterBar->addWidget(m_showOverriddenOnlyCheck);
    }

    rootLayout->addLayout(filterBar);

    m_tabs = new QTabWidget(this);
    rootLayout->addWidget(m_tabs, 1);

    const auto& allSpecs = Config::BuildConfigSchema::allParameters();
    for (const std::string& tabName : Config::BuildConfigSchema::tabNames()) {
        auto* scroll = new QScrollArea(m_tabs);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);

        auto* page = new QWidget(scroll);
        auto* pageLayout = new QVBoxLayout(page);
        pageLayout->setContentsMargins(12, 8, 12, 12);
        pageLayout->setSpacing(10);

        // Collect distinct groups in this tab in deterministic schema order
        std::vector<std::string> groupOrder;
        for (const auto& spec : allSpecs) {
            if (spec.tab == tabName &&
                std::find(groupOrder.begin(), groupOrder.end(), spec.group) == groupOrder.end()) {
                groupOrder.push_back(spec.group);
            }
        }

        for (const std::string& groupName : groupOrder) {
            auto* groupBox = new QGroupBox(QString::fromStdString(groupName), page);
            auto* groupLayout = new QVBoxLayout(groupBox);
            groupLayout->setContentsMargins(12, 14, 12, 10);
            groupLayout->setSpacing(6);

            // Group header action row (Reset Group button)
            auto* grpHeaderRow = new QHBoxLayout();
            grpHeaderRow->addStretch();
            auto* resetGroupBtn = new QPushButton(
                m_mode == Mode::Global ? tr("Reset Group Defaults") : tr("Reset Group to Global"),
                groupBox);
            connect(resetGroupBtn, &QPushButton::clicked, this, [this, tabName, groupName]() {
                onResetGroup(tabName, groupName);
            });
            grpHeaderRow->addWidget(resetGroupBtn);
            groupLayout->addLayout(grpHeaderRow);

            GroupEntry gEntry;
            gEntry.tab = tabName;
            gEntry.group = groupName;
            gEntry.box = groupBox;

            bool hasEditableInGroup = false;

            for (const auto& spec : allSpecs) {
                if (spec.tab != tabName || spec.group != groupName) {
                    continue;
                }
                gEntry.keys.push_back(spec.key);
                if (m_mode == Mode::Global || spec.scope == Config::ParamScope::PerPartOverridable) {
                    hasEditableInGroup = true;
                }

                auto* rowWidget = new QWidget(groupBox);
                rowWidget->setStyleSheet("QWidget { background: transparent; }");
                auto* rowLayout = new QHBoxLayout(rowWidget);
                rowLayout->setContentsMargins(2, 2, 2, 2);
                rowLayout->setSpacing(8);

                const QString richTooltip = QString("<b>%1</b> (<code>%2</code>)<br/>%3")
                                                .arg(QString::fromStdString(spec.label),
                                                     QString::fromStdString(spec.key),
                                                     QString::fromStdString(spec.comment));

                auto* nameLbl = new QLabel(QString::fromStdString(spec.label), rowWidget);
                nameLbl->setMinimumWidth(235);
                nameLbl->setToolTip(richTooltip);
                rowLayout->addWidget(nameLbl, 2);

                QWidget* editor = nullptr;
                const std::string keyCopy = spec.key;

                switch (spec.type) {
                case Config::ParamValueType::Bool: {
                    auto* chk = new QCheckBox(tr("Enabled"), rowWidget);
                    connect(chk, &QCheckBox::toggled, this, [this, keyCopy](bool) {
                        onUserEditedKey(keyCopy);
                    });
                    editor = chk;
                    break;
                }
                case Config::ParamValueType::Int: {
                    auto* spn = new QSpinBox(rowWidget);
                    spn->setRange(static_cast<int>(spec.minVal), static_cast<int>(spec.maxVal));
                    if (!spec.unit.empty()) {
                        spn->setSuffix(QString(" %1").arg(QString::fromStdString(spec.unit)));
                    }
                    connect(spn, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, keyCopy](int) {
                        onUserEditedKey(keyCopy);
                    });
                    editor = spn;
                    break;
                }
                case Config::ParamValueType::Double: {
                    auto* dsp = new QDoubleSpinBox(rowWidget);
                    dsp->setDecimals(spec.decimals);
                    dsp->setRange(spec.minVal, spec.maxVal);
                    dsp->setSingleStep(spec.step);
                    if (!spec.unit.empty()) {
                        dsp->setSuffix(QString(" %1").arg(QString::fromStdString(spec.unit)));
                    }
                    connect(dsp, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, keyCopy](double) {
                        onUserEditedKey(keyCopy);
                    });
                    editor = dsp;
                    break;
                }
                case Config::ParamValueType::FreeString: {
                    auto* led = new QLineEdit(rowWidget);
                    connect(led, &QLineEdit::textChanged, this, [this, keyCopy](const QString&) {
                        onUserEditedKey(keyCopy);
                    });
                    editor = led;
                    break;
                }
                case Config::ParamValueType::EnumString: {
                    auto* cmb = new QComboBox(rowWidget);
                    for (const std::string& opt : spec.enumOptions) {
                        const QString display = opt.empty()
                                                    ? tr("(Inherit Primary Strategy)")
                                                    : QString::fromStdString(opt);
                        cmb->addItem(display, QString::fromStdString(opt));
                    }
                    connect(cmb, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, keyCopy](int) {
                        onUserEditedKey(keyCopy);
                    });
                    editor = cmb;
                    break;
                }
                }

                editor->setMinimumWidth(185);
                editor->setToolTip(richTooltip);
                rowLayout->addWidget(editor, 2);

                auto* badgeLbl = new QLabel(rowWidget);
                badgeLbl->setMinimumWidth(m_mode == Mode::PerPart ? 105 : 75);
                badgeLbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
                rowLayout->addWidget(badgeLbl);

                auto* resetBtn = new QPushButton(tr("Reset"), rowWidget);
                resetBtn->setFixedWidth(56);
                resetBtn->setToolTip(m_mode == Mode::Global
                                         ? tr("Reset '%1' to factory default").arg(QString::fromStdString(spec.key))
                                         : tr("Revert '%1' back to Global setting").arg(QString::fromStdString(spec.key)));
                connect(resetBtn, &QPushButton::clicked, this, [this, keyCopy]() {
                    onResetSingleKey(keyCopy);
                });
                rowLayout->addWidget(resetBtn);

                groupLayout->addWidget(rowWidget);

                RowWidgets rw;
                rw.spec = &spec;
                rw.rowContainer = rowWidget;
                rw.nameLabel = nameLbl;
                rw.editor = editor;
                rw.badgeLabel = badgeLbl;
                rw.resetKeyBtn = resetBtn;
                m_rows.emplace(spec.key, rw);
            }

            if (!hasEditableInGroup) {
                resetGroupBtn->setVisible(false);
            }

            pageLayout->addWidget(groupBox);
            m_groups.push_back(std::move(gEntry));
        }

        pageLayout->addStretch();
        scroll->setWidget(page);
        m_tabs->addTab(scroll, QString::fromStdString(tabName));
    }

    // Dedicated master-detail tab for the 22 thermal-segment laser & galvo scan styles
    m_stylesWidget = new LaserScanStylesWidget(
        m_mode == Mode::Global ? LaserScanStylesWidget::EditMode::Global
                               : LaserScanStylesWidget::EditMode::PerPart,
        m_tabs);
    if (m_mode == Mode::Global) {
        m_stylesWidget->bindGlobalState(&m_workingGlobal);
    } else {
        m_stylesWidget->bindPerPartState(&m_globalBaseline, &m_overrides);
    }
    connect(m_stylesWidget, &LaserScanStylesWidget::stylesModified, this, [this]() {
        if (!m_updatingWidgets) {
            emit valuesChanged();
        }
    });
    m_tabs->insertTab(2, m_stylesWidget, tr("Laser Scan Styles (22)"));
}

void ConfigParameterFormWidget::setGlobalConfig(const Config::BuildConfig& config) {
    m_globalBaseline = config;
    m_workingGlobal = config;
    refreshAllWidgetsFromState();
}

Config::BuildConfig ConfigParameterFormWidget::currentEffectiveConfig() const {
    if (m_mode == Mode::Global) {
        return m_workingGlobal;
    }
    return Config::BuildConfig::resolveForPart(m_globalBaseline, m_overrides);
}

void ConfigParameterFormWidget::resetAllToSchemaDefaults() {
    m_workingGlobal.resetToDefaults();
    refreshAllWidgetsFromState();
    emit valuesChanged();
}

void ConfigParameterFormWidget::setCurrentTabIndex(int index) {
    if (m_tabs && index >= 0 && index < m_tabs->count()) {
        m_tabs->setCurrentIndex(index);
    }
}

void ConfigParameterFormWidget::setPerPartContext(const Config::BuildConfig& globalBaseline,
                                                  const Config::BuildConfigOverrides& initialOverrides) {
    m_globalBaseline = globalBaseline;
    m_overrides = initialOverrides;
    Config::BuildConfig::sanitizeOverrides(m_overrides, nullptr);
    refreshAllWidgetsFromState();
}

Config::BuildConfigOverrides ConfigParameterFormWidget::currentOverrides() const {
    Config::BuildConfigOverrides clean = m_overrides;
    Config::BuildConfig::sanitizeOverrides(clean, nullptr);
    return clean;
}

void ConfigParameterFormWidget::setOverrides(const Config::BuildConfigOverrides& overrides) {
    m_overrides = overrides;
    Config::BuildConfig::sanitizeOverrides(m_overrides, nullptr);
    refreshAllWidgetsFromState();
    emit valuesChanged();
}

void ConfigParameterFormWidget::clearAllOverrides() {
    if (m_overrides.empty()) {
        return;
    }
    m_overrides.clear();
    refreshAllWidgetsFromState();
    emit valuesChanged();
}

Config::ParamValue ConfigParameterFormWidget::readWidgetValue(const RowWidgets& row) const {
    switch (row.spec->type) {
    case Config::ParamValueType::Bool:
        return static_cast<QCheckBox*>(row.editor)->isChecked();
    case Config::ParamValueType::Int:
        return static_cast<QSpinBox*>(row.editor)->value();
    case Config::ParamValueType::Double:
        return static_cast<QDoubleSpinBox*>(row.editor)->value();
    case Config::ParamValueType::EnumString:
        return static_cast<QComboBox*>(row.editor)->currentData().toString().toStdString();
    case Config::ParamValueType::FreeString:
        return static_cast<QLineEdit*>(row.editor)->text().trimmed().toStdString();
    }
    return false;
}

void ConfigParameterFormWidget::writeWidgetValue(RowWidgets& row, const Config::ParamValue& val) {
    switch (row.spec->type) {
    case Config::ParamValueType::Bool: {
        auto* chk = static_cast<QCheckBox*>(row.editor);
        const QSignalBlocker b(chk);
        if (const auto* bv = std::get_if<bool>(&val)) chk->setChecked(*bv);
        break;
    }
    case Config::ParamValueType::Int: {
        auto* spn = static_cast<QSpinBox*>(row.editor);
        const QSignalBlocker b(spn);
        if (const auto* iv = std::get_if<int>(&val)) spn->setValue(*iv);
        break;
    }
    case Config::ParamValueType::Double: {
        auto* dsp = static_cast<QDoubleSpinBox*>(row.editor);
        const QSignalBlocker b(dsp);
        if (const auto* dv = std::get_if<double>(&val)) dsp->setValue(*dv);
        break;
    }
    case Config::ParamValueType::FreeString: {
        auto* led = static_cast<QLineEdit*>(row.editor);
        const QSignalBlocker b(led);
        if (const auto* sv = std::get_if<std::string>(&val)) led->setText(QString::fromStdString(*sv));
        break;
    }
    case Config::ParamValueType::EnumString: {
        auto* cmb = static_cast<QComboBox*>(row.editor);
        const QSignalBlocker b(cmb);
        if (const auto* sv = std::get_if<std::string>(&val)) {
            const int idx = cmb->findData(QString::fromStdString(*sv));
            if (idx >= 0) cmb->setCurrentIndex(idx);
        }
        break;
    }
    }
}

void ConfigParameterFormWidget::refreshAllWidgetsFromState() {
    m_updatingWidgets = true;
    const Config::BuildConfig effective = currentEffectiveConfig();

    for (auto& kv : m_rows) {
        RowWidgets& row = kv.second;
        writeWidgetValue(row, effective.value(row.spec->key));
        updateRowVisualState(row);
    }

    updateConditionalEnablement();
    if (m_stylesWidget) {
        m_stylesWidget->refreshFromBoundState();
    }
    applySearchFilter();
    m_updatingWidgets = false;
}

void ConfigParameterFormWidget::updateRowVisualState(RowWidgets& row) {
    const auto& spec = *row.spec;
    const bool dark = ThemeManager::instance().isDark();
    const QString normalColor = dark ? QStringLiteral("#E2E8F0") : QStringLiteral("#0F172A");
    const QString accentColor = dark ? QStringLiteral("#38BDF8") : QStringLiteral("#1D4ED8");
    const QString mutedColor  = dark ? QStringLiteral("#64748B") : QStringLiteral("#64748B");

    if (m_mode == Mode::Global) {
        const bool isDefault = Config::BuildConfigSchema::valuesEqual(
            m_workingGlobal.value(spec.key), spec.defaultValue);
        row.nameLabel->setStyleSheet(
            QString("QLabel { color: %1; font-weight: %2; font-size: 12px; }")
                .arg(isDefault ? normalColor : accentColor,
                     isDefault ? QStringLiteral("500") : QStringLiteral("700")));
        if (spec.scope == Config::ParamScope::GlobalLocked) {
            row.badgeLabel->setText(tr("Plate-Global"));
            row.badgeLabel->setStyleSheet(
                QString("QLabel { color: %1; font-size: 10px; font-weight: 600; }").arg(mutedColor));
        } else {
            row.badgeLabel->setText(isDefault ? QString() : tr("Modified"));
            row.badgeLabel->setStyleSheet(
                QString("QLabel { color: %1; font-size: 10px; font-weight: 600; }").arg(accentColor));
        }
        row.resetKeyBtn->setEnabled(!isDefault);
    } else {
        // Mode::PerPart
        if (spec.scope == Config::ParamScope::GlobalLocked) {
            row.editor->setEnabled(false);
            row.resetKeyBtn->setVisible(false);
            row.nameLabel->setStyleSheet(
                QString("QLabel { color: %1; font-weight: 500; font-size: 12px; }").arg(mutedColor));
            row.badgeLabel->setText(tr("Global Locked"));
            row.badgeLabel->setStyleSheet(
                dark ? "QLabel { color: #FCA5A5; background: rgba(185,28,28,0.28); border: 1px solid #EF4444;"
                       " border-radius: 3px; padding: 1px 5px; font-size: 10px; font-weight: 700; }"
                     : "QLabel { color: #C0392B; background: #FDEDEC; border: 1px solid #F5B7B1;"
                       " border-radius: 3px; padding: 1px 5px; font-size: 10px; font-weight: 700; }");
        } else {
            const bool isOverridden = (m_overrides.find(spec.key) != m_overrides.end());
            row.resetKeyBtn->setVisible(true);
            row.resetKeyBtn->setEnabled(isOverridden);
            row.nameLabel->setStyleSheet(
                QString("QLabel { color: %1; font-weight: %2; font-size: 12px; }")
                    .arg(isOverridden ? accentColor : normalColor,
                         isOverridden ? QStringLiteral("700") : QStringLiteral("400")));
            if (isOverridden) {
                row.badgeLabel->setText(tr("Overridden"));
                row.badgeLabel->setStyleSheet(
                    dark ? "QLabel { color: #7DD3FC; background: rgba(2,132,199,0.26); border: 1px solid #38BDF8;"
                           " border-radius: 3px; padding: 1px 5px; font-size: 10px; font-weight: 700; }"
                         : "QLabel { color: #1F618D; background: #EBF5FB; border: 1px solid #AED6F1;"
                           " border-radius: 3px; padding: 1px 5px; font-size: 10px; font-weight: 700; }");
            } else {
                row.badgeLabel->setText(tr("Inherited"));
                row.badgeLabel->setStyleSheet(
                    QString("QLabel { color: %1; font-size: 10px; }").arg(mutedColor));
            }
        }
    }
}

void ConfigParameterFormWidget::updateConditionalEnablement() {
    const Config::BuildConfig eff = currentEffectiveConfig();
    const bool supMaster = eff.getBool("support_material", true);
    const bool sup3d     = eff.getBool("support_3d_mesh_enabled", true);
    const std::string supType = eff.getString("support_type", "tree");
    const bool expMesh   = eff.getBool("support_export_mesh", true);
    const bool expLowRes = eff.getBool("support_export_low_res", true);

    for (auto& kv : m_rows) {
        RowWidgets& row = kv.second;
        const auto& spec = *row.spec;

        if (m_mode == Mode::PerPart && spec.scope == Config::ParamScope::GlobalLocked) {
            row.editor->setEnabled(false);
            continue;
        }

        bool enabled = true;
        if (spec.group == "Legacy 2D Support Fallback") {
            enabled = supMaster && !sup3d;
        } else if (spec.tab == "3D Supports" && spec.key != "support_3d_mesh_enabled") {
            enabled = supMaster && sup3d;
            if (spec.key == "support_pillar_shape" && supType != "pillar") {
                enabled = false;
            }
        } else if (spec.key == "support_3d_mesh_enabled" ||
                   spec.key == "support_material_enforce_layers" ||
                   spec.key == "support_material_threshold") {
            enabled = supMaster;
        } else if (spec.key == "support_export_low_res") {
            enabled = expMesh;
        } else if (spec.key == "support_export_circle_facets") {
            enabled = expMesh && expLowRes;
        }

        row.editor->setEnabled(enabled);
    }
}

void ConfigParameterFormWidget::applySearchFilter() {
    const QString query = m_searchEdit ? m_searchEdit->text().trimmed().toLower() : QString();
    const bool onlyOverridden = (m_showOverriddenOnlyCheck && m_showOverriddenOnlyCheck->isChecked());
    if (m_stylesWidget) {
        m_stylesWidget->setFilter(query, onlyOverridden);
    }

    for (auto& g : m_groups) {
        int visibleInGroup = 0;
        for (const std::string& key : g.keys) {
            auto it = m_rows.find(key);
            if (it == m_rows.end()) continue;
            RowWidgets& rw = it->second;

            bool match = true;
            if (onlyOverridden && m_mode == Mode::PerPart) {
                match = (m_overrides.find(key) != m_overrides.end());
            }
            if (match && !query.isEmpty()) {
                const QString hay = QString("%1 %2 %3")
                                        .arg(QString::fromStdString(rw.spec->label),
                                             QString::fromStdString(rw.spec->key),
                                             QString::fromStdString(rw.spec->comment))
                                        .toLower();
                match = hay.contains(query);
            }
            rw.rowContainer->setVisible(match);
            if (match) {
                ++visibleInGroup;
            }
        }
        g.box->setVisible(visibleInGroup > 0);
    }
}

void ConfigParameterFormWidget::onUserEditedKey(const std::string& key) {
    if (m_updatingWidgets) {
        return;
    }
    auto it = m_rows.find(key);
    if (it == m_rows.end()) {
        return;
    }

    RowWidgets& row = it->second;
    const Config::ParamValue val = readWidgetValue(row);

    if (m_mode == Mode::Global) {
        m_workingGlobal.setValue(key, val);
    } else if (row.spec->scope == Config::ParamScope::PerPartOverridable) {
        m_overrides[key] = val;
    }

    updateRowVisualState(row);
    updateConditionalEnablement();
    if (m_stylesWidget &&
        (key == "layer_thickness" || key.rfind("machine_limits.", 0) == 0)) {
        m_stylesWidget->refreshFromBoundState(); // VED & bounds depend on these
    }
    emit valuesChanged();
}

void ConfigParameterFormWidget::onResetSingleKey(const std::string& key) {
    auto it = m_rows.find(key);
    if (it == m_rows.end()) {
        return;
    }
    RowWidgets& row = it->second;
    m_updatingWidgets = true;
    if (m_mode == Mode::Global) {
        m_workingGlobal.setValue(key, row.spec->defaultValue);
        writeWidgetValue(row, row.spec->defaultValue);
    } else {
        m_overrides.erase(key);
        writeWidgetValue(row, m_globalBaseline.value(key));
    }
    updateRowVisualState(row);
    updateConditionalEnablement();
    applySearchFilter();
    m_updatingWidgets = false;
    emit valuesChanged();
}

void ConfigParameterFormWidget::onResetGroup(const std::string& tab, const std::string& group) {
    if (m_mode == Mode::Global) {
        m_workingGlobal.resetGroupToDefaults(tab, group);
    } else {
        for (const auto& spec : Config::BuildConfigSchema::allParameters()) {
            if (spec.tab == tab && spec.group == group) {
                m_overrides.erase(spec.key);
            }
        }
    }
    refreshAllWidgetsFromState();
    emit valuesChanged();
}

} // namespace Presentation
} // namespace MarcSLM
