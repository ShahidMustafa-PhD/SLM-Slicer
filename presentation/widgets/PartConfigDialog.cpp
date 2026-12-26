#include "PartConfigDialog.hpp"
#include "../commands/SceneCommands.hpp"
#include "../theme/ThemeManager.hpp"
#include "../../infrastructure/config/JsoncConfigReader.hpp"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QUndoStack>
#include <QVBoxLayout>

namespace MarcSLM {
namespace Presentation {

PartConfigDialog::PartConfigDialog(Scene::BuildPlateScene* scene,
                                   QUndoStack* undoStack,
                                   QWidget* parent)
    : QDialog(parent)
    , m_scene(scene)
    , m_undoStack(undoStack)
{
    setWindowFlags(windowFlags() | Qt::WindowMinMaxButtonsHint);
    setWindowTitle(tr("Per-Part DMLS Process & Laser Parameter Assignment"));
    resize(1040, 750);
    setMinimumSize(880, 640);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    // Header card: target parts + locked layer thickness + copy/preset tools
    auto* headerCard = new QWidget(this);
    headerCard->setObjectName(QStringLiteral("dialogHeaderCard"));
    auto* headerLayout = new QVBoxLayout(headerCard);
    headerLayout->setContentsMargins(12, 10, 12, 10);
    headerLayout->setSpacing(8);

    auto* row1 = new QHBoxLayout();
    m_targetSummaryLabel = new QLabel(headerCard);
    m_targetSummaryLabel->setStyleSheet("QLabel { font-weight: 700; font-size: 13px; }");
    row1->addWidget(m_targetSummaryLabel, 1);

    m_lockedLayerBannerLabel = new QLabel(headerCard);
    m_lockedLayerBannerLabel->setObjectName(QStringLiteral("statusPill"));
    m_lockedLayerBannerLabel->setToolTip(
        tr("All parts on the build plate share one physical recoater Z step. Edit Layer Thickness in Global Settings."));
    row1->addWidget(m_lockedLayerBannerLabel);
    headerLayout->addLayout(row1);

    auto* row2 = new QHBoxLayout();
    row2->setSpacing(6);

    auto* copyLbl = new QLabel(tr("Copy Overrides From:"), headerCard);
    copyLbl->setStyleSheet("QLabel { font-size: 11px; font-weight: 600; }");
    row2->addWidget(copyLbl);

    m_copyFromCombo = new QComboBox(headerCard);
    m_copyFromCombo->setMinimumWidth(200);
    row2->addWidget(m_copyFromCombo);

    auto* copyBtn = new QPushButton(tr("Copy"), headerCard);
    connect(copyBtn, &QPushButton::clicked, this, &PartConfigDialog::onCopyFromPartClicked);
    row2->addWidget(copyBtn);

    row2->addStretch();

    auto* loadPresetBtn = new QPushButton(tr("Load Preset..."), headerCard);
    connect(loadPresetBtn, &QPushButton::clicked, this, &PartConfigDialog::onLoadPresetClicked);
    row2->addWidget(loadPresetBtn);

    auto* savePresetBtn = new QPushButton(tr("Save Preset..."), headerCard);
    connect(savePresetBtn, &QPushButton::clicked, this, &PartConfigDialog::onSavePresetClicked);
    row2->addWidget(savePresetBtn);

    auto* resetAllBtn = new QPushButton(tr("Reset Part to Global"), headerCard);
    connect(resetAllBtn, &QPushButton::clicked, this, &PartConfigDialog::onResetToGlobalClicked);
    row2->addWidget(resetAllBtn);

    headerLayout->addLayout(row2);
    root->addWidget(headerCard);

    // Schema-driven PerPart parameter form
    m_form = new ConfigParameterFormWidget(ConfigParameterFormWidget::Mode::PerPart, this);
    connect(m_form, &ConfigParameterFormWidget::valuesChanged,
            this, &PartConfigDialog::refreshHeaderAndValidation);
    root->addWidget(m_form, 1);

    // Override summary & validation banner
    m_statusBannerLabel = new QLabel(this);
    m_statusBannerLabel->setWordWrap(true);
    root->addWidget(m_statusBannerLabel);

    // Footer buttons
    auto* footer = new QHBoxLayout();
    footer->addStretch();

    auto* cancelBtn = new QPushButton(tr("Cancel"), this);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    footer->addWidget(cancelBtn);

    m_applyButton = new QPushButton(tr("Apply to Selected Part(s)"), this);
    m_applyButton->setObjectName(QStringLiteral("primaryApplyBtn"));
    connect(m_applyButton, &QPushButton::clicked, this, &PartConfigDialog::onApplyClicked);
    footer->addWidget(m_applyButton);

    root->addLayout(footer);
}

void PartConfigDialog::openForParts(const QList<Scene::PartId>& partIds) {
    if (!m_scene || partIds.isEmpty()) {
        return;
    }
    m_targetPartIds.clear();
    for (Scene::PartId id : partIds) {
        if (m_scene->part(id) != nullptr) {
            m_targetPartIds.push_back(id);
        }
    }
    if (m_targetPartIds.isEmpty()) {
        return;
    }

    const Scene::ScenePart* primary = m_scene->part(m_targetPartIds.front());
    const Config::BuildConfig& globalCfg = m_scene->globalConfig();
    const Config::BuildConfigOverrides initialOverrides = primary ? primary->configOverrides
                                                                  : Config::BuildConfigOverrides{};

    populateCopyFromPartCombo();
    m_form->setPerPartContext(globalCfg, initialOverrides);
    refreshHeaderAndValidation();

    show();
    raise();
    activateWindow();
}

void PartConfigDialog::populateCopyFromPartCombo() {
    m_copyFromCombo->clear();
    if (!m_scene) {
        return;
    }
    for (const Scene::ScenePart* p : m_scene->allPartsOrdered()) {
        if (!p) continue;
        m_copyFromCombo->addItem(
            QString("#%1: %2 (%3 override%4)")
                .arg(p->id)
                .arg(p->name)
                .arg(p->customOverrideCount())
                .arg(p->customOverrideCount() == 1 ? "" : "s"),
            p->id);
    }
}

void PartConfigDialog::refreshHeaderAndValidation() {
    if (!m_scene || m_targetPartIds.isEmpty()) {
        return;
    }

    const Config::BuildConfig& globalCfg = m_scene->globalConfig();
    m_lockedLayerBannerLabel->setText(
        tr("Layer Thickness: %1 mm (Global-Locked)")
            .arg(globalCfg.getDouble("layer_thickness", 0.2), 0, 'f', 3));

    if (m_targetPartIds.size() == 1) {
        const Scene::ScenePart* p = m_scene->part(m_targetPartIds.front());
        const QString dir = p ? QFileInfo(p->sourceFilePath).absolutePath() : m_scene->activeModelDirectory();
        m_targetSummaryLabel->setText(
            p ? tr("Part #%1: %2  (Config Folder: %3)").arg(p->id).arg(p->name, dir)
              : tr("Single Part"));
    } else {
        m_targetSummaryLabel->setText(
            tr("Batch Experiment Selection: %1 Parts (each saves its own <name>_part<id>_config.json)")
                .arg(m_targetPartIds.size()));
    }

    const Config::BuildConfig eff = m_form->currentEffectiveConfig();
    const auto errors = eff.validate();
    const int ovCount = m_form->overrideCount();

    if (errors.empty()) {
        m_statusBannerLabel->setText(
            ovCount > 0
                ? tr("%1 custom parameter override(s) active. Dedicated JSONC config file(s) will be saved in the STL directory and linked to the part(s).")
                      .arg(ovCount)
                : tr("0 overrides active — part(s) will inherit the Global Build Configuration directly."));
        m_statusBannerLabel->setStyleSheet(
            ThemeManager::instance().isDark()
                ? "QLabel { background: rgba(2,132,199,0.20); color: #7DD3FC; border: 1px solid #38BDF8;"
                  " border-radius: 4px; padding: 6px 10px; font-size: 11px; }"
                : "QLabel { background: #EBF5FB; color: #1F618D; border: 1px solid #AED6F1;"
                  " border-radius: 4px; padding: 6px 10px; font-size: 11px; }");
        m_applyButton->setEnabled(true);
    } else {
        QStringList errList;
        for (const auto& e : errors) {
            errList << QString::fromStdString(e);
        }
        m_statusBannerLabel->setText(tr("Validation Error: %1").arg(errList.join(" | ")));
        m_statusBannerLabel->setStyleSheet(
            ThemeManager::instance().isDark()
                ? "QLabel { background: rgba(239,68,68,0.22); color: #FCA5A5; border: 1px solid #EF4444;"
                  " border-radius: 4px; padding: 6px 10px; font-size: 11px; font-weight: 600; }"
                : "QLabel { background: #FDEDEC; color: #C0392B; border: 1px solid #F5B7B1;"
                  " border-radius: 4px; padding: 6px 10px; font-size: 11px; font-weight: 600; }");
        m_applyButton->setEnabled(false);
    }
}

void PartConfigDialog::onCopyFromPartClicked() {
    if (!m_scene || m_copyFromCombo->count() == 0) {
        return;
    }
    const Scene::PartId srcId = m_copyFromCombo->currentData().toInt();
    const Scene::ScenePart* srcPart = m_scene->part(srcId);
    if (!srcPart) {
        return;
    }
    m_form->setOverrides(srcPart->configOverrides);
}

void PartConfigDialog::onLoadPresetClicked() {
    const QString startDir = m_scene ? m_scene->activeModelDirectory() : QString();
    const QString path = QFileDialog::getOpenFileName(
        this,
        tr("Load Parameter Override Preset"),
        startDir,
        tr("JSONC Preset / Config (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    Config::BuildConfigOverrides loaded;
    QString err;
    if (!Infrastructure::JsoncConfigReader::readOverridesPresetJsonc(path, loaded, err)) {
        QMessageBox::warning(this, tr("Failed to Load Preset"), err);
        return;
    }
    m_form->setOverrides(loaded);
}

void PartConfigDialog::onSavePresetClicked() {
    const Config::BuildConfigOverrides ov = m_form->currentOverrides();
    if (ov.empty()) {
        QMessageBox::information(this, tr("No Overrides to Save"),
                                 tr("Modify one or more parameters before saving an override preset."));
        return;
    }
    const QString startDir = m_scene ? m_scene->activeModelDirectory() : QString();
    const QString defaultFile = QDir(startDir.isEmpty() ? QDir::currentPath() : startDir)
                                    .filePath(QStringLiteral("dmls_experiment_preset.json"));
    const QString path = QFileDialog::getSaveFileName(
        this,
        tr("Save Parameter Override Preset"),
        defaultFile,
        tr("JSONC Preset (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    QString err;
    if (!Infrastructure::JsoncConfigReader::writeOverridesPresetJsonc(path, ov, err)) {
        QMessageBox::critical(this, tr("Failed to Save Preset"), err);
    }
}

void PartConfigDialog::onResetToGlobalClicked() {
    m_form->clearAllOverrides();
}

void PartConfigDialog::onApplyClicked() {
    if (!m_scene) {
        return;
    }
    const Config::BuildConfig eff = m_form->currentEffectiveConfig();
    if (!eff.validate().empty()) {
        refreshHeaderAndValidation();
        return;
    }

    Config::BuildConfigOverrides newOverrides = m_form->currentOverrides();
    Config::BuildConfig::sanitizeOverrides(newOverrides, &m_scene->globalConfig());

    std::vector<std::pair<Scene::PartId, Config::BuildConfigOverrides>> before;
    std::vector<std::pair<Scene::PartId, Config::BuildConfigOverrides>> after;

    for (Scene::PartId id : m_targetPartIds) {
        const Scene::ScenePart* p = m_scene->part(id);
        if (!p) continue;
        if (p->configOverrides != newOverrides) {
            before.emplace_back(id, p->configOverrides);
            after.emplace_back(id, newOverrides);
        }
    }

    if (!after.empty()) {
        if (m_undoStack) {
            const QString cmdText = newOverrides.empty()
                                        ? tr("Reset Part Parameters to Global")
                                        : tr("Apply Per-Part Parameters (%1 override%2)")
                                              .arg(newOverrides.size())
                                              .arg(newOverrides.size() == 1 ? "" : "s");
            m_undoStack->push(new SetPartConfigsCommand(
                m_scene, std::move(before), std::move(after), cmdText));
        } else {
            for (const auto& entry : after) {
                m_scene->setPartConfigOverrides(entry.first, entry.second);
            }
        }
    }

    accept();
}

} // namespace Presentation
} // namespace MarcSLM
