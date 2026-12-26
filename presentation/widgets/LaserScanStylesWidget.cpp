#include "LaserScanStylesWidget.hpp"
#include "../theme/ThemeManager.hpp"

#include <QAbstractItemView>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFont>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace MarcSLM {
namespace Presentation {

namespace {

QString modeShortName(int mode) {
    switch (mode) {
    case 0:  return QStringLiteral("CW (0)");
    case 1:  return QStringLiteral("Support (1)");
    case 2:  return QStringLiteral("Point (2)");
    default: return QString::number(mode);
    }
}

} // namespace

LaserScanStylesWidget::LaserScanStylesWidget(EditMode mode, QWidget* parent)
    : QWidget(parent)
    , m_mode(mode)
{
    buildUi();
}

void LaserScanStylesWidget::bindGlobalState(Config::BuildConfig* workingGlobal) {
    m_workingGlobal = workingGlobal;
    m_globalBaseline = nullptr;
    m_overrides = nullptr;
    refreshFromBoundState();
}

void LaserScanStylesWidget::bindPerPartState(const Config::BuildConfig* globalBaseline,
                                             Config::BuildConfigOverrides* workingOverrides) {
    m_workingGlobal = nullptr;
    m_globalBaseline = globalBaseline;
    m_overrides = workingOverrides;
    refreshFromBoundState();
}

Config::BuildConfig LaserScanStylesWidget::resolvedConfig() const {
    if (m_mode == EditMode::Global) {
        return m_workingGlobal ? *m_workingGlobal : Config::BuildConfig{};
    }
    const Config::BuildConfig base = m_globalBaseline ? *m_globalBaseline : Config::BuildConfig{};
    if (!m_overrides) {
        return base;
    }
    return Config::BuildConfig::resolveForPart(base, *m_overrides);
}

const Config::LaserBuildStyle* LaserScanStylesWidget::currentSelectedStyle(const Config::BuildConfig& eff) const {
    return eff.findBuildStyle(m_selectedStyleId);
}

int LaserScanStylesWidget::countStyleOverrides(int styleId) const {
    if (!m_overrides) return 0;
    int count = 0;
    for (const auto& kv : *m_overrides) {
        int sid = 0;
        std::string fld;
        if (Config::BuildConfigSchema::parseStyleOverrideKey(kv.first, sid, fld) && sid == styleId) {
            ++count;
        }
    }
    return count;
}

bool LaserScanStylesWidget::isStyleModifiedFromDefault(const Config::LaserBuildStyle& st) const {
    const auto* def = Config::BuildConfigSchema::findDefaultBuildStyle(st.id);
    return def ? !st.equalsTuning(*def) : false;
}

void LaserScanStylesWidget::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 10);
    root->setSpacing(8);

    // 1. Top Filter & Batch Action Bar
    auto* topBar = new QHBoxLayout();
    topBar->setSpacing(8);

    auto* catLbl = new QLabel(tr("Scan Segment Family:"), this);
    catLbl->setStyleSheet("QLabel { font-weight: 700; }");
    topBar->addWidget(catLbl);

    m_categoryCombo = new QComboBox(this);
    m_categoryCombo->setMinimumWidth(220);
    m_categoryCombo->addItem(tr("All Scan Segments (22)"), -1);
    m_categoryCombo->addItem(tr("Core Part Contours & Hatches (6)"), static_cast<int>(Config::LaserStyleCategory::CorePart));
    m_categoryCombo->addItem(tr("Hollow Shell 1 Segments (6)"), static_cast<int>(Config::LaserStyleCategory::HollowShell1));
    m_categoryCombo->addItem(tr("Hollow Shell 2 Segments (6)"), static_cast<int>(Config::LaserStyleCategory::HollowShell2));
    m_categoryCombo->addItem(tr("Supports & Point Sequence (4)"), static_cast<int>(Config::LaserStyleCategory::SupportsAndPoints));
    connect(m_categoryCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        applyRowVisibilityFilter(resolvedConfig());
    });
    topBar->addWidget(m_categoryCombo);

    topBar->addStretch(1);

    m_copyGalvoBtn = new QPushButton(tr("Apply Jump/Delays to Visible Segments"), this);
    m_copyGalvoBtn->setToolTip(
        tr("Copies Jump Speed, Jump Delay, Mark Delay, and Polygon Delay from the selected segment to all visible rows"));
    connect(m_copyGalvoBtn, &QPushButton::clicked, this, &LaserScanStylesWidget::onCopyGalvoTimingsToVisible);
    topBar->addWidget(m_copyGalvoBtn);

    m_resetAllStylesBtn = new QPushButton(
        m_mode == EditMode::Global ? tr("Reset All 22 Styles") : tr("Reset All Styles to Global"),
        this);
    connect(m_resetAllStylesBtn, &QPushButton::clicked, this, &LaserScanStylesWidget::onResetAllSegments);
    topBar->addWidget(m_resetAllStylesBtn);

    root->addLayout(topBar);

    // 2. 22-Row Thermal-Segment Overview Table
    m_table = new QTableWidget(static_cast<int>(Config::kCanonicalBuildStyleCount), 11, this);
    m_table->setHorizontalHeaderLabels({
        tr("ID"),
        tr("Scan Segment"),
        tr("Target Region"),
        tr("Mode"),
        tr("Power (W)"),
        tr("Speed (mm/s)"),
        tr("Focus (mm)"),
        tr("Hatch (mm)"),
        tr("VED / Pulse"),
        tr("Jump (mm/s)"),
        m_mode == EditMode::Global ? tr("State") : tr("Part State")
    });
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(25);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);

    connect(m_table, &QTableWidget::currentCellChanged,
            this, [this](int currentRow, int, int, int) {
        if (m_updatingUi || currentRow < 0) return;
        const QTableWidgetItem* idItem = m_table->item(currentRow, 0);
        if (!idItem) return;
        const int sid = idItem->data(Qt::UserRole).toInt();
        if (sid >= 1 && sid <= static_cast<int>(Config::kCanonicalBuildStyleCount)) {
            m_selectedStyleId = sid;
            loadSelectedStyleIntoInspector(resolvedConfig());
        }
    });

    root->addWidget(m_table, 1);

    // 3. Lower Detail Editor Card for Selected Scan Segment
    m_detailBox = new QGroupBox(tr("Selected Scan Segment Parameters"), this);
    auto* detailVBox = new QVBoxLayout(m_detailBox);
    detailVBox->setContentsMargins(12, 12, 12, 10);
    detailVBox->setSpacing(8);

    auto* headerRow = new QHBoxLayout();
    m_segmentHeaderLabel = new QLabel(m_detailBox);
    m_segmentHeaderLabel->setStyleSheet("QLabel { font-weight: 700; font-size: 13px; color: #38BDF8; }");
    headerRow->addWidget(m_segmentHeaderLabel, 1);

    m_resetSegmentBtn = new QPushButton(
        m_mode == EditMode::Global ? tr("Reset Segment Defaults") : tr("Reset Segment to Global"),
        m_detailBox);
    connect(m_resetSegmentBtn, &QPushButton::clicked, this, &LaserScanStylesWidget::onResetSelectedSegment);
    headerRow->addWidget(m_resetSegmentBtn);
    detailVBox->addLayout(headerRow);

    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(6);

    auto makeLbl = [&](const QString& text, const QString& tip = QString()) {
        auto* l = new QLabel(text, m_detailBox);
        if (!tip.isEmpty()) l->setToolTip(tip);
        return l;
    };

    // Column Group 1 (cols 0..1): Laser Power, Speed, Focus, Hatch, Mode, ID
    m_spnLaserId = new QSpinBox(m_detailBox);
    m_spnLaserId->setRange(1, 16);
    connect(m_spnLaserId, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
        onFieldEdited("laserId", v);
    });

    m_cmbLaserMode = new QComboBox(m_detailBox);
    m_cmbLaserMode->addItem(tr("0 — Continuous Wave (Core)"), 0);
    m_cmbLaserMode->addItem(tr("1 — Modulated (Supports)"), 1);
    m_cmbLaserMode->addItem(tr("2 — Pulsed Point Exposure"), 2);
    connect(m_cmbLaserMode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        onFieldEdited("laserMode", m_cmbLaserMode->currentData().toInt());
    });

    m_dspLaserPower = new QDoubleSpinBox(m_detailBox);
    m_dspLaserPower->setDecimals(1);
    m_dspLaserPower->setRange(0.0, 1000.0);
    m_dspLaserPower->setSingleStep(5.0);
    m_dspLaserPower->setSuffix(QStringLiteral(" W"));
    connect(m_dspLaserPower, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        onFieldEdited("laserPower", v);
    });

    m_dspLaserSpeed = new QDoubleSpinBox(m_detailBox);
    m_dspLaserSpeed->setDecimals(1);
    m_dspLaserSpeed->setRange(0.0, 10000.0);
    m_dspLaserSpeed->setSingleStep(25.0);
    m_dspLaserSpeed->setSuffix(QStringLiteral(" mm/s"));
    connect(m_dspLaserSpeed, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        onFieldEdited("laserSpeed", v);
    });

    m_dspLaserFocus = new QDoubleSpinBox(m_detailBox);
    m_dspLaserFocus->setDecimals(2);
    m_dspLaserFocus->setRange(-20.0, 20.0);
    m_dspLaserFocus->setSingleStep(0.01);
    m_dspLaserFocus->setSuffix(QStringLiteral(" mm"));
    connect(m_dspLaserFocus, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        onFieldEdited("laserFocus", v);
    });

    m_dspHatchSpacing = new QDoubleSpinBox(m_detailBox);
    m_dspHatchSpacing->setDecimals(3);
    m_dspHatchSpacing->setRange(0.000, 5.000);
    m_dspHatchSpacing->setSingleStep(0.005);
    m_dspHatchSpacing->setSuffix(QStringLiteral(" mm"));
    connect(m_dspHatchSpacing, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        onFieldEdited("hatchSpacing", v);
    });

    grid->addWidget(makeLbl(tr("Laser Power:")),      0, 0);
    grid->addWidget(m_dspLaserPower,                  0, 1);
    grid->addWidget(makeLbl(tr("Scan Speed:")),       1, 0);
    grid->addWidget(m_dspLaserSpeed,                  1, 1);
    grid->addWidget(makeLbl(tr("Beam Focus:")),       2, 0);
    grid->addWidget(m_dspLaserFocus,                  2, 1);
    grid->addWidget(makeLbl(tr("Segment Hatch:")),    3, 0);
    grid->addWidget(m_dspHatchSpacing,                3, 1);
    grid->addWidget(makeLbl(tr("Laser Mode:")),       4, 0);
    grid->addWidget(m_cmbLaserMode,                   4, 1);

    // Column Group 2 (cols 2..3): Point Exposure & Energy Readout
    m_dspPointDistance = new QDoubleSpinBox(m_detailBox);
    m_dspPointDistance->setDecimals(3);
    m_dspPointDistance->setRange(0.000, 5.000);
    m_dspPointDistance->setSingleStep(0.005);
    m_dspPointDistance->setSuffix(QStringLiteral(" mm"));
    connect(m_dspPointDistance, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        onFieldEdited("pointDistance", v);
    });

    m_spnPointDelay = new QSpinBox(m_detailBox);
    m_spnPointDelay->setRange(0, 100000);
    m_spnPointDelay->setSuffix(QStringLiteral(" µs"));
    connect(m_spnPointDelay, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
        onFieldEdited("pointDelay", v);
    });

    m_spnPointExposure = new QSpinBox(m_detailBox);
    m_spnPointExposure->setRange(0, 100000);
    m_spnPointExposure->setSuffix(QStringLiteral(" µs"));
    connect(m_spnPointExposure, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
        onFieldEdited("pointExposureTime", v);
    });

    m_lblLockedLayerThickness = new QLabel(m_detailBox);
    m_lblLockedLayerThickness->setObjectName(QStringLiteral("statusPill"));

    m_lblVedBadge = new QLabel(m_detailBox);
    m_lblVedBadge->setAlignment(Qt::AlignCenter);

    grid->addWidget(makeLbl(tr("Laser Source ID:")),  0, 2);
    grid->addWidget(m_spnLaserId,                     0, 3);
    grid->addWidget(makeLbl(tr("Point Distance:")),   1, 2);
    grid->addWidget(m_dspPointDistance,               1, 3);
    grid->addWidget(makeLbl(tr("Point Delay:")),      2, 2);
    grid->addWidget(m_spnPointDelay,                  2, 3);
    grid->addWidget(makeLbl(tr("Point Exposure:")),   3, 2);
    grid->addWidget(m_spnPointExposure,               3, 3);
    grid->addWidget(makeLbl(tr("Energy Density:")),   4, 2);
    grid->addWidget(m_lblVedBadge,                    4, 3);

    // Column Group 3 (cols 4..6): Galvo Jump & SCANLAB RTC Delays (us -> 10us ticks)
    m_dspJumpSpeed = new QDoubleSpinBox(m_detailBox);
    m_dspJumpSpeed->setDecimals(1);
    m_dspJumpSpeed->setRange(1.0, 20000.0);
    m_dspJumpSpeed->setSingleStep(50.0);
    m_dspJumpSpeed->setSuffix(QStringLiteral(" mm/s"));
    connect(m_dspJumpSpeed, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        onFieldEdited("jumpSpeed", v);
    });

    m_dspJumpDelay = new QDoubleSpinBox(m_detailBox);
    m_dspJumpDelay->setDecimals(1);
    m_dspJumpDelay->setRange(0.0, 100000.0);
    m_dspJumpDelay->setSingleStep(10.0);
    m_dspJumpDelay->setSuffix(QStringLiteral(" µs"));
    connect(m_dspJumpDelay, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        onFieldEdited("jumpDelay", v);
    });
    m_lblJumpTicks = new QLabel(m_detailBox);
    m_lblJumpTicks->setStyleSheet("QLabel { color: #7F8C8D; font-size: 10px; }");

    m_dspMarkDelay = new QDoubleSpinBox(m_detailBox);
    m_dspMarkDelay->setDecimals(1);
    m_dspMarkDelay->setRange(0.0, 100000.0);
    m_dspMarkDelay->setSingleStep(10.0);
    m_dspMarkDelay->setSuffix(QStringLiteral(" µs"));
    connect(m_dspMarkDelay, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        onFieldEdited("markDelay", v);
    });
    m_lblMarkTicks = new QLabel(m_detailBox);
    m_lblMarkTicks->setStyleSheet("QLabel { color: #7F8C8D; font-size: 10px; }");

    m_dspPolygonDelay = new QDoubleSpinBox(m_detailBox);
    m_dspPolygonDelay->setDecimals(1);
    m_dspPolygonDelay->setRange(0.0, 100000.0);
    m_dspPolygonDelay->setSingleStep(5.0);
    m_dspPolygonDelay->setSuffix(QStringLiteral(" µs"));
    connect(m_dspPolygonDelay, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        onFieldEdited("polygonDelay", v);
    });
    m_lblPolygonTicks = new QLabel(m_detailBox);
    m_lblPolygonTicks->setStyleSheet("QLabel { color: #7F8C8D; font-size: 10px; }");

    grid->addWidget(makeLbl(tr("Jump Speed:")),       0, 4);
    grid->addWidget(m_dspJumpSpeed,                   0, 5);
    grid->addWidget(makeLbl(tr("Layer Z (Locked):")), 4, 4);
    grid->addWidget(m_lblLockedLayerThickness,        4, 5, 1, 2);

    grid->addWidget(makeLbl(tr("Jump Delay:")),       1, 4);
    grid->addWidget(m_dspJumpDelay,                   1, 5);
    grid->addWidget(m_lblJumpTicks,                   1, 6);

    grid->addWidget(makeLbl(tr("Mark Delay:")),       2, 4);
    grid->addWidget(m_dspMarkDelay,                   2, 5);
    grid->addWidget(m_lblMarkTicks,                   2, 6);

    grid->addWidget(makeLbl(tr("Polygon Delay:")),    3, 4);
    grid->addWidget(m_dspPolygonDelay,                3, 5);
    grid->addWidget(m_lblPolygonTicks,                3, 6);

    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(3, 1);
    grid->setColumnStretch(5, 1);

    detailVBox->addLayout(grid);
    root->addWidget(m_detailBox);
}

void LaserScanStylesWidget::syncEditorBoundsWithLimits(const Config::BuildConfig& eff) {
    const double maxPwr = eff.getDouble("machine_limits.max_laser_power_w", 1000.0);
    const double maxSpd = eff.getDouble("machine_limits.max_scan_speed_mm_s", 10000.0);
    const double maxJmp = eff.getDouble("machine_limits.max_jump_speed_mm_s", 20000.0);

    const QSignalBlocker b1(m_dspLaserPower);
    const QSignalBlocker b2(m_dspLaserSpeed);
    const QSignalBlocker b3(m_dspJumpSpeed);
    m_dspLaserPower->setMaximum(std::max(50.0, maxPwr));
    m_dspLaserSpeed->setMaximum(std::max(100.0, maxSpd));
    m_dspJumpSpeed->setMaximum(std::max(100.0, maxJmp));
}

void LaserScanStylesWidget::refreshFromBoundState() {
    m_updatingUi = true;
    const Config::BuildConfig eff = resolvedConfig();
    syncEditorBoundsWithLimits(eff);
    populateTableRows(eff);
    loadSelectedStyleIntoInspector(eff);
    applyRowVisibilityFilter(eff);
    m_updatingUi = false;
}

void LaserScanStylesWidget::setFilter(const QString& searchQuery, bool onlyOverridden) {
    m_searchQuery = searchQuery.trimmed().toLower();
    m_onlyOverridden = onlyOverridden;
    applyRowVisibilityFilter(resolvedConfig());
}

void LaserScanStylesWidget::populateTableRows(const Config::BuildConfig& eff) {
    const double lt = eff.getDouble("layer_thickness", 0.2);
    const double maxVedWarn = eff.getDouble("machine_limits.max_ved_warn_j_mm3", 350.0);
    const auto& styles = eff.buildStyles();

    const bool dark = ThemeManager::instance().isDark();
    const QColor normalFg = dark ? QColor(0xE2, 0xE8, 0xF0) : QColor(0x0F, 0x17, 0x2A);
    const QColor accentFg = dark ? QColor(0x38, 0xBD, 0xF8) : QColor(0x1D, 0x4E, 0xD8);
    const QColor warnFg   = dark ? QColor(0xF8, 0x71, 0x71) : QColor(0xC0, 0x39, 0x2B);
    const QColor mutedFg  = QColor(0x64, 0x74, 0x8B);

    int rowToSelect = 0;
    for (std::size_t i = 0; i < styles.size(); ++i) {
        const Config::LaserBuildStyle& st = styles[i];
        const int row = static_cast<int>(i);
        if (st.id == m_selectedStyleId) {
            rowToSelect = row;
        }

        const int ovCount = countStyleOverrides(st.id);
        const bool highlighted = (m_mode == EditMode::Global)
                                     ? isStyleModifiedFromDefault(st)
                                     : (ovCount > 0);

        auto setCell = [&](int col, const QString& text, Qt::Alignment align = Qt::AlignLeft | Qt::AlignVCenter) {
            QTableWidgetItem* item = m_table->item(row, col);
            if (!item) {
                item = new QTableWidgetItem();
                m_table->setItem(row, col, item);
            }
            item->setText(text);
            item->setTextAlignment(align);

            QFont f = item->font();
            f.setBold(col == 1 && highlighted);
            item->setFont(f);

            item->setForeground(QBrush((col == 1 && highlighted) ? accentFg : normalFg));
            return item;
        };

        QTableWidgetItem* idItem = setCell(0, QStringLiteral("#%1").arg(st.id), Qt::AlignCenter);
        idItem->setData(Qt::UserRole, st.id);

        setCell(1, QString::fromStdString(st.name));
        setCell(2, QString::fromStdString(st.description));
        setCell(3, modeShortName(st.laserMode), Qt::AlignCenter);
        setCell(4, QString::number(st.laserPower, 'f', 1), Qt::AlignRight | Qt::AlignVCenter);
        setCell(5, QString::number(st.laserSpeed, 'f', 1), Qt::AlignRight | Qt::AlignVCenter);
        setCell(6, QString::number(st.laserFocus, 'f', 2), Qt::AlignRight | Qt::AlignVCenter);
        setCell(7, QString::number(st.hatchSpacing, 'f', 3), Qt::AlignRight | Qt::AlignVCenter);

        const double ved = st.computeVedJPerMm3(lt);
        QString vedText;
        if (st.laserMode == 2 || st.laserSpeed <= 1e-6 || st.hatchSpacing <= 1e-6) {
            vedText = QStringLiteral("%1 mJ").arg(st.computePointEnergyMj(), 0, 'f', 2);
        } else {
            vedText = QStringLiteral("%1 J/mm³").arg(ved, 0, 'f', 1);
        }
        QTableWidgetItem* vedItem = setCell(8, vedText, Qt::AlignRight | Qt::AlignVCenter);
        if (ved > maxVedWarn) {
            vedItem->setForeground(QBrush(warnFg));
            QFont vf = vedItem->font();
            vf.setBold(true);
            vedItem->setFont(vf);
        }

        setCell(9, QString::number(st.jumpSpeed, 'f', 0), Qt::AlignRight | Qt::AlignVCenter);

        QString stateText;
        if (m_mode == EditMode::Global) {
            stateText = highlighted ? tr("Modified") : tr("Default");
        } else {
            stateText = (ovCount > 0) ? tr("Overridden (%1)").arg(ovCount) : tr("Inherited");
        }
        QTableWidgetItem* stateItem = setCell(10, stateText, Qt::AlignCenter);
        stateItem->setForeground(QBrush(highlighted ? accentFg : mutedFg));
    }

    if (m_table->currentRow() != rowToSelect) {
        m_table->selectRow(rowToSelect);
    }
}

void LaserScanStylesWidget::loadSelectedStyleIntoInspector(const Config::BuildConfig& eff) {
    const Config::LaserBuildStyle* st = currentSelectedStyle(eff);
    if (!st) return;

    const bool prevUpdating = m_updatingUi;
    m_updatingUi = true;

    const double lt = eff.getDouble("layer_thickness", 0.2);
    const double maxVedWarn = eff.getDouble("machine_limits.max_ved_warn_j_mm3", 350.0);

    m_segmentHeaderLabel->setText(
        tr("Segment #%1 — %2  (%3 | %4)")
            .arg(st->id)
            .arg(QString::fromStdString(st->name),
                 QString::fromStdString(st->description),
                 QString::fromUtf8(Config::BuildConfigSchema::styleCategoryDisplayName(st->category))));

    const bool canReset = (m_mode == EditMode::Global)
                              ? isStyleModifiedFromDefault(*st)
                              : (countStyleOverrides(st->id) > 0);
    m_resetSegmentBtn->setEnabled(canReset);

    m_spnLaserId->setValue(st->laserId);
    const int modeIdx = m_cmbLaserMode->findData(st->laserMode);
    if (modeIdx >= 0) m_cmbLaserMode->setCurrentIndex(modeIdx);

    m_dspLaserPower->setValue(st->laserPower);
    m_dspLaserSpeed->setValue(st->laserSpeed);
    m_dspLaserFocus->setValue(st->laserFocus);
    m_dspHatchSpacing->setValue(st->hatchSpacing);

    m_dspPointDistance->setValue(st->pointDistance);
    m_spnPointDelay->setValue(st->pointDelay);
    m_spnPointExposure->setValue(st->pointExposureTime);

    m_lblLockedLayerThickness->setText(QStringLiteral("%1 mm").arg(lt, 0, 'f', 3));

    const double ved = st->computeVedJPerMm3(lt);
    if (st->laserMode == 2 || st->laserSpeed <= 1e-6 || st->hatchSpacing <= 1e-6) {
        m_lblVedBadge->setText(tr("Pulse: %1 mJ").arg(st->computePointEnergyMj(), 0, 'f', 2));
        m_lblVedBadge->setStyleSheet(
            "QLabel { background: #EBF5FB; color: #1F618D; border: 1px solid #AED6F1;"
            " border-radius: 4px; padding: 3px 8px; font-weight: 700; }");
    } else if (ved > maxVedWarn) {
        m_lblVedBadge->setText(tr("%1 J/mm³ (High)").arg(ved, 0, 'f', 1));
        m_lblVedBadge->setStyleSheet(
            "QLabel { background: #FDEDEC; color: #C0392B; border: 1px solid #F5B7B1;"
            " border-radius: 4px; padding: 3px 8px; font-weight: 700; }");
    } else {
        m_lblVedBadge->setText(tr("%1 J/mm³").arg(ved, 0, 'f', 1));
        m_lblVedBadge->setStyleSheet(
            "QLabel { background: #EAFAF1; color: #1E8449; border: 1px solid #A9DFBF;"
            " border-radius: 4px; padding: 3px 8px; font-weight: 700; }");
    }

    m_dspJumpSpeed->setValue(st->jumpSpeed);
    m_dspJumpDelay->setValue(st->jumpDelay);
    m_lblJumpTicks->setText(tr("(%1 ticks)").arg(st->jumpDelay / 10.0, 0, 'f', 1));

    m_dspMarkDelay->setValue(st->markDelay);
    m_lblMarkTicks->setText(tr("(%1 ticks)").arg(st->markDelay / 10.0, 0, 'f', 1));

    m_dspPolygonDelay->setValue(st->polygonDelay);
    m_lblPolygonTicks->setText(tr("(%1 ticks)").arg(st->polygonDelay / 10.0, 0, 'f', 1));

    m_updatingUi = prevUpdating;
}

void LaserScanStylesWidget::applyRowVisibilityFilter(const Config::BuildConfig& eff) {
    const int catFilter = m_categoryCombo ? m_categoryCombo->currentData().toInt() : -1;
    const auto& styles = eff.buildStyles();

    for (std::size_t i = 0; i < styles.size(); ++i) {
        const auto& st = styles[i];
        bool visible = true;

        if (catFilter >= 0 && static_cast<int>(st.category) != catFilter) {
            visible = false;
        }
        if (visible && m_onlyOverridden && m_mode == EditMode::PerPart) {
            visible = (countStyleOverrides(st.id) > 0);
        }
        if (visible && !m_searchQuery.isEmpty()) {
            const QString hay = QString("#%1 %2 %3 %4 laser power speed focus hatch jump delay")
                                    .arg(st.id)
                                    .arg(QString::fromStdString(st.name),
                                         QString::fromStdString(st.description),
                                         QString::fromUtf8(Config::BuildConfigSchema::styleCategoryDisplayName(st.category)))
                                    .toLower();
            visible = hay.contains(m_searchQuery);
        }

        m_table->setRowHidden(static_cast<int>(i), !visible);
    }
}

void LaserScanStylesWidget::onFieldEdited(std::string_view fieldName, const Config::ParamValue& val) {
    if (m_updatingUi) return;

    if (m_mode == EditMode::Global) {
        if (!m_workingGlobal) return;
        m_workingGlobal->setBuildStyleField(m_selectedStyleId, fieldName, val);
    } else {
        if (!m_overrides || !m_globalBaseline) return;
        const std::string ovKey = Config::BuildConfigSchema::makeStyleOverrideKey(m_selectedStyleId, fieldName);
        if (Config::BuildConfigSchema::valuesEqual(val, m_globalBaseline->value(ovKey))) {
            m_overrides->erase(ovKey);
        } else {
            (*m_overrides)[ovKey] = val;
        }
    }

    const Config::BuildConfig eff = resolvedConfig();
    m_updatingUi = true;
    populateTableRows(eff);
    loadSelectedStyleIntoInspector(eff);
    applyRowVisibilityFilter(eff);
    m_updatingUi = false;

    emit stylesModified();
}

void LaserScanStylesWidget::onResetSelectedSegment() {
    if (m_mode == EditMode::Global) {
        if (!m_workingGlobal) return;
        m_workingGlobal->resetBuildStyleToDefault(m_selectedStyleId);
    } else {
        if (!m_overrides) return;
        for (const std::string& fld : Config::BuildConfigSchema::editableStyleFieldNames()) {
            m_overrides->erase(Config::BuildConfigSchema::makeStyleOverrideKey(m_selectedStyleId, fld));
        }
    }
    refreshFromBoundState();
    emit stylesModified();
}

void LaserScanStylesWidget::onResetAllSegments() {
    if (m_mode == EditMode::Global) {
        if (!m_workingGlobal) return;
        m_workingGlobal->resetAllBuildStylesToDefaults();
    } else {
        if (!m_overrides) return;
        for (auto it = m_overrides->begin(); it != m_overrides->end(); ) {
            int sid = 0;
            std::string fld;
            if (Config::BuildConfigSchema::parseStyleOverrideKey(it->first, sid, fld)) {
                it = m_overrides->erase(it);
            } else {
                ++it;
            }
        }
    }
    refreshFromBoundState();
    emit stylesModified();
}

void LaserScanStylesWidget::onCopyGalvoTimingsToVisible() {
    const Config::BuildConfig eff = resolvedConfig();
    const Config::LaserBuildStyle* src = currentSelectedStyle(eff);
    if (!src) return;

    const double jSpd = src->jumpSpeed;
    const double jDly = src->jumpDelay;
    const double mDly = src->markDelay;
    const double pDly = src->polygonDelay;

    for (int row = 0; row < m_table->rowCount(); ++row) {
        if (m_table->isRowHidden(row)) continue;
        const QTableWidgetItem* idItem = m_table->item(row, 0);
        if (!idItem) continue;
        const int sid = idItem->data(Qt::UserRole).toInt();

        if (m_mode == EditMode::Global && m_workingGlobal) {
            m_workingGlobal->setBuildStyleField(sid, "jumpSpeed", jSpd);
            m_workingGlobal->setBuildStyleField(sid, "jumpDelay", jDly);
            m_workingGlobal->setBuildStyleField(sid, "markDelay", mDly);
            m_workingGlobal->setBuildStyleField(sid, "polygonDelay", pDly);
        } else if (m_mode == EditMode::PerPart && m_overrides && m_globalBaseline) {
            auto applyOrPrune = [&](const char* fld, double v) {
                const std::string k = Config::BuildConfigSchema::makeStyleOverrideKey(sid, fld);
                if (Config::BuildConfigSchema::valuesEqual(v, m_globalBaseline->value(k))) {
                    m_overrides->erase(k);
                } else {
                    (*m_overrides)[k] = v;
                }
            };
            applyOrPrune("jumpSpeed", jSpd);
            applyOrPrune("jumpDelay", jDly);
            applyOrPrune("markDelay", mDly);
            applyOrPrune("polygonDelay", pDly);
        }
    }

    refreshFromBoundState();
    emit stylesModified();
}

} // namespace Presentation
} // namespace MarcSLM
