#include "MeshInterconversionDialog.hpp"
#include "../theme/ThemeManager.hpp"
#include "../../core/io/MarcMeshIoContract.hpp"
#include "../../core/scene/TransformMath.hpp"

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTextEdit>
#include <QThread>
#include <QUrl>
#include <QVBoxLayout>

#include <cmath>

namespace MarcSLM {
namespace Presentation {

MeshInterconversionDialog::MeshInterconversionDialog(Infrastructure::MarcApiService* apiService,
                                                     QWidget* parent)
    : QDialog(parent)
    , m_apiService(apiService)
{
    if (m_apiService) {
        m_catalog = m_apiService->meshFormatCatalog();
    }
    setMinimumSize(680, 650);
    resize(730, 700);
    buildUi();
    populateFormatCombos();
    updateDynamicFormatOptions();
}

MeshInterconversionDialog::~MeshInterconversionDialog() {
    cancelAndJoinWorker();
}

void MeshInterconversionDialog::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(14, 12, 14, 12);
    root->setSpacing(8);

    // -------------------------------------------------------------------------
    // 1A. Source File Group (File-to-File Mode)
    // -------------------------------------------------------------------------
    m_sourceFileGroup = new QGroupBox(tr("1. Source 3D Mesh File"), this);
    auto* srcLay = new QVBoxLayout(m_sourceFileGroup);
    srcLay->setSpacing(6);

    auto* srcPathRow = new QHBoxLayout();
    srcPathRow->setSpacing(6);
    m_srcPathEdit = new QLineEdit(m_sourceFileGroup);
    m_srcPathEdit->setPlaceholderText(tr("Select source .stl, .obj, .amf, .3mf, or .pov/.inc file..."));
    m_srcBrowseBtn = new QPushButton(tr("Browse..."), m_sourceFileGroup);
    srcPathRow->addWidget(m_srcPathEdit, 1);
    srcPathRow->addWidget(m_srcBrowseBtn);
    srcLay->addLayout(srcPathRow);

    auto* srcMetaRow = new QHBoxLayout();
    srcMetaRow->setSpacing(8);
    m_detectedBadgeLabel = new QLabel(tr("Detected: —"), m_sourceFileGroup);
    srcMetaRow->addWidget(m_detectedBadgeLabel, 1);

    srcMetaRow->addWidget(new QLabel(tr("Source Override:"), m_sourceFileGroup));
    m_srcFormatCombo = new QComboBox(m_sourceFileGroup);
    m_srcFormatCombo->setMinimumWidth(165);
    srcMetaRow->addWidget(m_srcFormatCombo);
    srcLay->addLayout(srcMetaRow);
    root->addWidget(m_sourceFileGroup);

    // -------------------------------------------------------------------------
    // 1B. Selected Build-Plate Model Summary Group (Export Loaded Model Mode)
    // -------------------------------------------------------------------------
    m_loadedPartGroup = new QGroupBox(tr("1. Selected Build-Plate Model"), this);
    auto* partLay = new QVBoxLayout(m_loadedPartGroup);
    m_loadedPartSummaryLabel = new QLabel(m_loadedPartGroup);
    m_loadedPartSummaryLabel->setWordWrap(true);
    partLay->addWidget(m_loadedPartSummaryLabel);
    m_loadedPartGroup->setVisible(false);
    root->addWidget(m_loadedPartGroup);

    // -------------------------------------------------------------------------
    // 2. Target Format & Destination Save Path
    // -------------------------------------------------------------------------
    auto* dstGroup = new QGroupBox(tr("2. Target Format && Destination File"), this);
    auto* dstForm = new QFormLayout(dstGroup);
    dstForm->setHorizontalSpacing(10);
    dstForm->setVerticalSpacing(6);

    m_dstFormatCombo = new QComboBox(dstGroup);
    dstForm->addRow(tr("Target Format:"), m_dstFormatCombo);

    auto* dstPathRow = new QWidget(dstGroup);
    auto* dstPathLay = new QHBoxLayout(dstPathRow);
    dstPathLay->setContentsMargins(0, 0, 0, 0);
    dstPathLay->setSpacing(6);
    m_dstPathEdit = new QLineEdit(dstPathRow);
    m_dstPathEdit->setPlaceholderText(tr("Choose destination file path via Save As..."));
    m_dstBrowseBtn = new QPushButton(tr("Save As..."), dstPathRow);
    dstPathLay->addWidget(m_dstPathEdit, 1);
    dstPathLay->addWidget(m_dstBrowseBtn);
    dstForm->addRow(tr("Destination:"), dstPathRow);
    root->addWidget(dstGroup);

    // -------------------------------------------------------------------------
    // 3. Format-Specific, Geometry & Atomic File-Safety Options
    // -------------------------------------------------------------------------
    auto* optGroup = new QGroupBox(tr("3. Format && Coordinate Options"), this);
    auto* optLay = new QVBoxLayout(optGroup);
    optLay->setSpacing(6);

    // STL Target row
    m_stlTargetRow = new QWidget(optGroup);
    auto* stlLay = new QHBoxLayout(m_stlTargetRow);
    stlLay->setContentsMargins(0, 0, 0, 0);
    stlLay->addWidget(new QLabel(tr("STL Encoding:"), m_stlTargetRow));
    m_stlEncodingCombo = new QComboBox(m_stlTargetRow);
    m_stlEncodingCombo->addItem(tr("Binary STL (Compact, High Precision — Default)"), false);
    m_stlEncodingCombo->addItem(tr("ASCII STL (Human-Readable Text)"), true);
    stlLay->addWidget(m_stlEncodingCombo, 1);
    optLay->addWidget(m_stlTargetRow);

    // AMF Target row
    m_amfTargetRow = new QWidget(optGroup);
    auto* amfLay = new QHBoxLayout(m_amfTargetRow);
    amfLay->setContentsMargins(0, 0, 0, 0);
    m_chkAmfCompressed = new QCheckBox(tr("Write ZIP-Compressed AMF Package (smaller file size)"), m_amfTargetRow);
    amfLay->addWidget(m_chkAmfCompressed);
    optLay->addWidget(m_amfTargetRow);

    // POV Target row
    m_povTargetRow = new QWidget(optGroup);
    auto* povSyntaxLay = new QHBoxLayout(m_povTargetRow);
    povSyntaxLay->setContentsMargins(0, 0, 0, 0);
    povSyntaxLay->addWidget(new QLabel(tr("POV-Ray Syntax:"), m_povTargetRow));
    m_povMeshSyntaxCombo = new QComboBox(m_povTargetRow);
    m_povMeshSyntaxCombo->addItem(tr("Indexed mesh2 (Compact, Fast — Default)"), false);
    m_povMeshSyntaxCombo->addItem(tr("Legacy triangle mesh"), true);
    povSyntaxLay->addWidget(m_povMeshSyntaxCombo, 1);
    optLay->addWidget(m_povTargetRow);

    // POV Axis row (shown whenever source OR target is POV)
    m_povAxisRow = new QWidget(optGroup);
    auto* povAxisLay = new QHBoxLayout(m_povAxisRow);
    povAxisLay->setContentsMargins(0, 0, 0, 0);
    povAxisLay->addWidget(new QLabel(tr("POV Axis Mapping:"), m_povAxisRow));
    m_povAxisCombo = new QComboBox(m_povAxisRow);
    m_povAxisCombo->addItem(tr("Preserve (X, Y, Z) Verbatim"), static_cast<int>(MARC_POV_AXIS_PRESERVE_XYZ));
    m_povAxisCombo->addItem(tr("Swap Y <-> Z && Flip Winding (POV LH Y-Up <-> AM RH Z-Up)"),
                            static_cast<int>(MARC_POV_AXIS_LH_YUP_TO_RH_ZUP));
    povAxisLay->addWidget(m_povAxisCombo, 1);
    optLay->addWidget(m_povAxisRow);

    // Unit Scale row
    auto* unitRow = new QHBoxLayout();
    unitRow->setSpacing(6);
    unitRow->addWidget(new QLabel(tr("Input Unit Scale:"), optGroup));
    m_unitPresetCombo = new QComboBox(optGroup);
    m_unitPresetCombo->addItem(tr("Auto (Honor File Unit / Default mm)"), 0.0);
    m_unitPresetCombo->addItem(tr("Millimeters — mm (x1.0)"), 1.0);
    m_unitPresetCombo->addItem(tr("Centimeters — cm (x10.0)"), 10.0);
    m_unitPresetCombo->addItem(tr("Meters — m (x1000.0)"), 1000.0);
    m_unitPresetCombo->addItem(tr("Inches — in (x25.4)"), 25.4);
    m_unitPresetCombo->addItem(tr("Custom Factor..."), -1.0);
    unitRow->addWidget(m_unitPresetCombo, 1);

    m_unitCustomSpin = new QDoubleSpinBox(optGroup);
    m_unitCustomSpin->setRange(0.0001, 10000.0);
    m_unitCustomSpin->setDecimals(4);
    m_unitCustomSpin->setValue(1.0);
    m_unitCustomSpin->setVisible(false);
    unitRow->addWidget(m_unitCustomSpin);
    optLay->addLayout(unitRow);

    // Checkboxes grid
    m_chkBakeWorldTrafo = new QCheckBox(
        tr("Bake Build-Plate World Transform (export at placed XYZ, Roll/Pitch/Yaw && Scale)"), optGroup);
    m_chkBakeWorldTrafo->setChecked(true);
    m_chkBakeWorldTrafo->setVisible(false);
    optLay->addWidget(m_chkBakeWorldTrafo);

    auto* flagsGrid = new QGridLayout();
    flagsGrid->setHorizontalSpacing(12);
    flagsGrid->setVerticalSpacing(4);
    m_chkRepairMesh = new QCheckBox(tr("Repair Manifold / Winding Topology"), optGroup);
    m_chkCenterXy   = new QCheckBox(tr("Center XY Bounding Box at (0, 0)"), optGroup);
    m_chkDropZ0     = new QCheckBox(tr("Shift Minimum Z to 0.00 mm"), optGroup);
    m_chkOverwrite  = new QCheckBox(tr("Allow Overwrite of Existing File"), optGroup);
    m_chkCreateDirs = new QCheckBox(tr("Create Missing Parent Directories"), optGroup);
    m_chkCreateDirs->setChecked(true);

    flagsGrid->addWidget(m_chkRepairMesh, 0, 0);
    flagsGrid->addWidget(m_chkCenterXy,   0, 1);
    flagsGrid->addWidget(m_chkDropZ0,     1, 0);
    flagsGrid->addWidget(m_chkCreateDirs, 1, 1);
    flagsGrid->addWidget(m_chkOverwrite,  2, 0, 1, 2);
    optLay->addLayout(flagsGrid);
    root->addWidget(optGroup);

    // -------------------------------------------------------------------------
    // 4. Live Stage Progress & Structured Diagnostics
    // -------------------------------------------------------------------------
    auto* execGroup = new QGroupBox(tr("4. Live Pipeline Progress && Diagnostics"), this);
    auto* execLay = new QVBoxLayout(execGroup);
    execLay->setSpacing(5);

    m_stageStatusLabel = new QLabel(tr("Ready."), execGroup);
    execLay->addWidget(m_stageStatusLabel);

    m_progressBar = new QProgressBar(execGroup);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_progressBar->setFixedHeight(18);
    execLay->addWidget(m_progressBar);

    m_diagnosticsLog = new QTextEdit(execGroup);
    m_diagnosticsLog->setReadOnly(true);
    m_diagnosticsLog->setMinimumHeight(88);
    m_diagnosticsLog->setPlaceholderText(tr("Structured ABI v2.2 diagnostics (Info / Warning / Error) appear here..."));
    execLay->addWidget(m_diagnosticsLog, 1);
    root->addWidget(execGroup, 1);

    // -------------------------------------------------------------------------
    // 5. Completion Summary Card
    // -------------------------------------------------------------------------
    m_summaryGroup = new QGroupBox(tr("Conversion Summary"), this);
    auto* sumLay = new QHBoxLayout(m_summaryGroup);
    sumLay->setSpacing(10);
    m_summaryMetricsLabel = new QLabel(m_summaryGroup);
    m_summaryMetricsLabel->setWordWrap(true);
    m_summaryMetricsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    sumLay->addWidget(m_summaryMetricsLabel, 1);

    m_openFolderBtn = new QPushButton(tr("Open Containing Folder"), m_summaryGroup);
    sumLay->addWidget(m_openFolderBtn, 0, Qt::AlignVCenter);
    m_summaryGroup->setVisible(false);
    root->addWidget(m_summaryGroup);

    // -------------------------------------------------------------------------
    // 6. Footer Action Buttons
    // -------------------------------------------------------------------------
    auto* footer = new QHBoxLayout();
    footer->setSpacing(8);
    footer->addStretch(1);

    m_cancelBtn = new QPushButton(tr("Cancel Operation"), this);
    m_cancelBtn->setEnabled(false);
    footer->addWidget(m_cancelBtn);

    m_runBtn = new QPushButton(tr("Convert Mesh"), this);
    m_runBtn->setObjectName(QStringLiteral("primaryApplyBtn"));
    m_runBtn->setDefault(true);
    footer->addWidget(m_runBtn);

    m_closeBtn = new QPushButton(tr("Close"), this);
    footer->addWidget(m_closeBtn);
    root->addLayout(footer);

    // Signal connections
    connect(m_srcBrowseBtn, &QPushButton::clicked, this, &MeshInterconversionDialog::browseSourceFile);
    connect(m_dstBrowseBtn, &QPushButton::clicked, this, &MeshInterconversionDialog::browseDestinationFile);
    connect(m_srcPathEdit, &QLineEdit::editingFinished, this, [this]() {
        sniffSourceFile(m_srcPathEdit->text().trimmed());
    });
    connect(m_srcFormatCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        updateDynamicFormatOptions();
    });
    connect(m_dstFormatCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        syncDestinationExtensionWithTargetFormat();
        updateDynamicFormatOptions();
    });
    connect(m_unitPresetCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        const double preset = m_unitPresetCombo->itemData(idx).toDouble();
        m_unitCustomSpin->setVisible(preset < 0.0);
    });
    connect(m_runBtn, &QPushButton::clicked, this, &MeshInterconversionDialog::startOperation);
    connect(m_cancelBtn, &QPushButton::clicked, this, [this]() {
        if (m_apiService) {
            m_apiService->cancelActiveOperation();
        }
        m_stageStatusLabel->setText(tr("Cancelling active operation..."));
    });
    connect(m_closeBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_openFolderBtn, &QPushButton::clicked, this, [this]() {
        if (!m_lastResolvedOutputPath.isEmpty()) {
            const QFileInfo fi(m_lastResolvedOutputPath);
            if (fi.dir().exists()) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absolutePath()));
            }
        }
    });
}

void MeshInterconversionDialog::populateFormatCombos() {
    if (m_apiService) {
        m_catalog = m_apiService->meshFormatCatalog();
    }

    {
        const QSignalBlocker bSrc(m_srcFormatCombo);
        m_srcFormatCombo->clear();
        m_srcFormatCombo->addItem(tr("Auto-Detect (Magic + Extension)"), static_cast<int>(MARC_MESH_FORMAT_AUTO));
        for (const auto& f : m_catalog.formats) {
            if ((f.capabilities & MARC_FMT_CAP_IMPORT) != 0u) {
                m_srcFormatCombo->addItem(
                    QString("%1 (%2)").arg(f.name, f.primaryExtension),
                    static_cast<int>(f.format));
            }
        }
    }

    {
        const QSignalBlocker bDst(m_dstFormatCombo);
        m_dstFormatCombo->clear();
        for (const auto& f : m_catalog.formats) {
            if ((f.capabilities & MARC_FMT_CAP_EXPORT) != 0u) {
                m_dstFormatCombo->addItem(
                    QString("%1 — %2").arg(f.name, f.dialogFilter),
                    static_cast<int>(f.format));
            }
        }
    }
}

void MeshInterconversionDialog::openFileToFile(const QString& initialDirectory) {
    if (!m_workerThread.isNull()) {
        raise();
        activateWindow();
        return;
    }

    m_mode = Mode::FileToFile;
    if (!initialDirectory.isEmpty()) {
        m_lastDirectory = initialDirectory;
    }
    populateFormatCombos();

    setWindowTitle(tr("MarcSLM — 3D Mesh Interconversion (STL / OBJ / AMF / 3MF / POV)"));
    m_sourceFileGroup->setVisible(true);
    m_loadedPartGroup->setVisible(false);
    m_chkBakeWorldTrafo->setVisible(false);
    m_runBtn->setText(tr("Convert Mesh"));

    m_summaryGroup->setVisible(false);
    m_diagnosticsLog->clear();
    m_progressBar->setValue(0);
    m_stageStatusLabel->setText(tr("Select source and destination files to begin."));
    updateDynamicFormatOptions();

    show();
    raise();
    activateWindow();
}

void MeshInterconversionDialog::openExportLoadedModel(
    const Infrastructure::LoadedModelExportRequest& seedRequest,
    MarcMeshFormat initialTargetFormat,
    const QString& prechosenOutputPath,
    bool autoStart) {
    if (!m_workerThread.isNull()) {
        raise();
        activateWindow();
        return;
    }

    m_mode = Mode::ExportLoadedModel;
    m_exportSeed = seedRequest;
    m_detectedSourceFormat = seedRequest.model.inputFormat;
    m_lastDirectory = QFileInfo(seedRequest.model.effectiveStlPath).absolutePath();
    populateFormatCombos();

    setWindowTitle(tr("MarcSLM — Export Selected Build-Plate Model"));
    m_sourceFileGroup->setVisible(false);
    m_loadedPartGroup->setVisible(true);
    m_chkBakeWorldTrafo->setVisible(true);
    m_chkBakeWorldTrafo->setChecked(true);
    m_runBtn->setText(tr("Export Model"));

    const auto& pl = seedRequest.model.explicitPlacement;
    const auto sz = seedRequest.model.expectedWorldBounds.size();
    m_loadedPartSummaryLabel->setText(
        tr("<b>%1</b> (Part ID #%2) &nbsp;|&nbsp; Source Format: <b>%3</b><br>"
           "World Size: %4 × %5 × %6 mm &nbsp;|&nbsp; Plate XYZ: (%7, %8, %9) mm &nbsp;|&nbsp; "
           "RPY: (%10°, %11°, %12°)")
            .arg(seedRequest.model.partName.toHtmlEscaped())
            .arg(seedRequest.model.partId)
            .arg(QString::fromUtf8(Core::Io::formatShortName(seedRequest.model.inputFormat)))
            .arg(sz[0], 0, 'f', 2)
            .arg(sz[1], 0, 'f', 2)
            .arg(sz[2], 0, 'f', 2)
            .arg(pl.xpos, 0, 'f', 2)
            .arg(pl.ypos, 0, 'f', 2)
            .arg(pl.zpos, 0, 'f', 2)
            .arg(Scene::TransformMath::radToDeg(pl.rollRad), 0, 'f', 1)
            .arg(Scene::TransformMath::radToDeg(pl.pitchRad), 0, 'f', 1)
            .arg(Scene::TransformMath::radToDeg(pl.yawRad), 0, 'f', 1));

    const MarcMeshFormat targetFmt = (initialTargetFormat == MARC_MESH_FORMAT_AUTO)
                                         ? MARC_MESH_FORMAT_STL
                                         : initialTargetFormat;
    for (int i = 0; i < m_dstFormatCombo->count(); ++i) {
        if (m_dstFormatCombo->itemData(i).toInt() == static_cast<int>(targetFmt)) {
            const QSignalBlocker b(m_dstFormatCombo);
            m_dstFormatCombo->setCurrentIndex(i);
            break;
        }
    }

    // Seed POV axis and unit scale from the loaded part's settings
    {
        const QSignalBlocker bPov(m_povAxisCombo);
        m_povAxisCombo->setCurrentIndex(
            seedRequest.model.povAxisMode == MARC_POV_AXIS_LH_YUP_TO_RH_ZUP ? 1 : 0);
    }
    {
        const QSignalBlocker bUnit(m_unitPresetCombo);
        m_unitPresetCombo->setCurrentIndex(0); // Loaded part's unit scale is already applied on import
        m_unitCustomSpin->setVisible(false);
    }

    if (!prechosenOutputPath.isEmpty()) {
        m_dstPathEdit->setText(QDir::toNativeSeparators(prechosenOutputPath));
        m_chkOverwrite->setChecked(true);
    } else {
        const QString ext = QString::fromUtf8(Core::Io::formatPrimaryExtension(targetFmt));
        const QString baseDir = m_lastDirectory.isEmpty() ? QDir::currentPath() : m_lastDirectory;
        m_dstPathEdit->setText(
            QDir::toNativeSeparators(QDir(baseDir).filePath(seedRequest.model.partName + QStringLiteral("_export") + ext)));
        m_chkOverwrite->setChecked(false);
    }

    m_summaryGroup->setVisible(false);
    m_diagnosticsLog->clear();
    m_progressBar->setValue(0);
    m_stageStatusLabel->setText(tr("Ready to export '%1'.").arg(seedRequest.model.partName));
    updateDynamicFormatOptions();

    show();
    raise();
    activateWindow();

    if (autoStart && !prechosenOutputPath.isEmpty()) {
        QMetaObject::invokeMethod(this, [this]() {
            startOperation();
        }, Qt::QueuedConnection);
    }
}

MarcMeshFormat MeshInterconversionDialog::currentSourceFormatOption() const {
    if (!m_srcFormatCombo) return MARC_MESH_FORMAT_AUTO;
    return static_cast<MarcMeshFormat>(m_srcFormatCombo->currentData().toInt());
}

MarcMeshFormat MeshInterconversionDialog::currentTargetFormat() const {
    if (!m_dstFormatCombo || m_dstFormatCombo->count() == 0) return MARC_MESH_FORMAT_STL;
    return static_cast<MarcMeshFormat>(m_dstFormatCombo->currentData().toInt());
}

MarcPovAxisMode MeshInterconversionDialog::currentPovAxisMode() const {
    if (!m_povAxisCombo) return MARC_POV_AXIS_PRESERVE_XYZ;
    return static_cast<MarcPovAxisMode>(m_povAxisCombo->currentData().toInt());
}

double MeshInterconversionDialog::currentUnitScaleOverride() const {
    if (!m_unitPresetCombo) return 0.0;
    const double preset = m_unitPresetCombo->currentData().toDouble();
    if (preset < 0.0) {
        return m_unitCustomSpin ? m_unitCustomSpin->value() : 1.0;
    }
    return preset;
}

std::uint32_t MeshInterconversionDialog::currentConvertFlags() const {
    std::uint32_t flags = MARC_CONV_FLAG_NONE;
    const MarcMeshFormat dst = currentTargetFormat();

    if (dst == MARC_MESH_FORMAT_STL && m_stlEncodingCombo && m_stlEncodingCombo->currentData().toBool()) {
        flags |= MARC_CONV_FLAG_STL_ASCII;
    }
    if (dst == MARC_MESH_FORMAT_AMF && m_chkAmfCompressed && m_chkAmfCompressed->isEnabled() &&
        m_chkAmfCompressed->isChecked()) {
        flags |= MARC_CONV_FLAG_AMF_COMPRESSED;
    }
    if (dst == MARC_MESH_FORMAT_POV && m_povMeshSyntaxCombo && m_povMeshSyntaxCombo->currentData().toBool()) {
        flags |= MARC_CONV_FLAG_POV_LEGACY_MESH;
    }
    if (m_chkRepairMesh && m_chkRepairMesh->isChecked()) {
        flags |= MARC_CONV_FLAG_REPAIR_MESH;
    }
    if (m_chkCenterXy && m_chkCenterXy->isChecked()) {
        flags |= MARC_CONV_FLAG_CENTER_XY;
    }
    if (m_chkDropZ0 && m_chkDropZ0->isChecked()) {
        flags |= MARC_CONV_FLAG_DROP_TO_Z0;
    }
    if (m_chkOverwrite && m_chkOverwrite->isChecked()) {
        flags |= MARC_CONV_FLAG_OVERWRITE_EXISTING;
    }
    if (m_chkCreateDirs && m_chkCreateDirs->isChecked()) {
        flags |= MARC_CONV_FLAG_CREATE_PARENT_DIRS;
    }
    if (m_mode == Mode::ExportLoadedModel && m_chkBakeWorldTrafo && m_chkBakeWorldTrafo->isChecked()) {
        flags |= MARC_CONV_FLAG_APPLY_WORLD_TRAFO;
    }
    return flags;
}

void MeshInterconversionDialog::updateDynamicFormatOptions() {
    const MarcMeshFormat dst = currentTargetFormat();
    const MarcMeshFormat explicitSrc = (m_mode == Mode::FileToFile)
                                           ? currentSourceFormatOption()
                                           : m_exportSeed.model.inputFormat;
    const bool srcIsPov = (explicitSrc == MARC_MESH_FORMAT_POV) ||
                          (explicitSrc == MARC_MESH_FORMAT_AUTO && m_detectedSourceFormat == MARC_MESH_FORMAT_POV);

    if (m_stlTargetRow) m_stlTargetRow->setVisible(dst == MARC_MESH_FORMAT_STL);
    if (m_amfTargetRow) {
        m_amfTargetRow->setVisible(dst == MARC_MESH_FORMAT_AMF);
        const bool canCompress = m_catalog.hasCapability(MARC_MESH_FORMAT_AMF, MARC_FMT_CAP_COMPRESSED);
        m_chkAmfCompressed->setEnabled(canCompress);
        if (!canCompress) {
            m_chkAmfCompressed->setChecked(false);
        }
    }
    if (m_povTargetRow) m_povTargetRow->setVisible(dst == MARC_MESH_FORMAT_POV);
    if (m_povAxisRow)   m_povAxisRow->setVisible(srcIsPov || dst == MARC_MESH_FORMAT_POV);
}

void MeshInterconversionDialog::sniffSourceFile(const QString& path) {
    m_detectedSourceFormat = MARC_MESH_FORMAT_AUTO;
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        m_detectedBadgeLabel->setText(tr("Detected: —"));
        m_detectedBadgeLabel->setStyleSheet(QString());
        updateDynamicFormatOptions();
        return;
    }

    const bool dark = ThemeManager::instance().isDark();
    const QString okColor   = dark ? QStringLiteral("#34D399") : QStringLiteral("#059669");
    const QString warnColor = dark ? QStringLiteral("#FBBF24") : QStringLiteral("#B45309");
    const QString errColor  = dark ? QStringLiteral("#F87171") : QStringLiteral("#DC2626");

    MarcMeshFormat detected = MARC_MESH_FORMAT_AUTO;
    QString err;
    if (m_apiService && m_apiService->detectMeshFormat(path, detected, err)) {
        m_detectedSourceFormat = detected;
        const bool mismatch = Core::Io::isFormatExtensionMismatched(path.toUtf8().toStdString(), detected);
        if (mismatch) {
            m_detectedBadgeLabel->setText(
                tr("Detected: %1 (Warning: extension mismatch!)")
                    .arg(QString::fromUtf8(Core::Io::formatDisplayName(detected))));
            m_detectedBadgeLabel->setStyleSheet(QString("color: %1; font-weight: 600;").arg(warnColor));
        } else {
            m_detectedBadgeLabel->setText(
                tr("Detected: %1").arg(QString::fromUtf8(Core::Io::formatDisplayName(detected))));
            m_detectedBadgeLabel->setStyleSheet(QString("color: %1; font-weight: 600;").arg(okColor));
        }
    } else {
        m_detectedBadgeLabel->setText(tr("Format Sniff Failed: %1").arg(err));
        m_detectedBadgeLabel->setStyleSheet(QString("color: %1;").arg(errColor));
    }

    // Auto-suggest destination path if still empty
    if (m_dstPathEdit->text().trimmed().isEmpty()) {
        const QFileInfo fi(path);
        QString stem = fi.completeBaseName();
        if (stem.endsWith(QStringLiteral(".amf"), Qt::CaseInsensitive)) {
            stem.chop(4);
        }
        const QString dstExt = QString::fromUtf8(Core::Io::formatPrimaryExtension(currentTargetFormat()));
        QString candidate = QDir(fi.absolutePath()).filePath(stem + dstExt);
        if (QDir::cleanPath(candidate).compare(QDir::cleanPath(fi.absoluteFilePath()), Qt::CaseInsensitive) == 0) {
            candidate = QDir(fi.absolutePath()).filePath(stem + QStringLiteral("_converted") + dstExt);
        }
        m_dstPathEdit->setText(QDir::toNativeSeparators(candidate));
    }

    updateDynamicFormatOptions();
}

void MeshInterconversionDialog::syncDestinationExtensionWithTargetFormat() {
    const QString current = m_dstPathEdit->text().trimmed();
    if (current.isEmpty()) {
        return;
    }
    const QFileInfo fi(current);
    QString stem = fi.completeBaseName();
    if (stem.endsWith(QStringLiteral(".amf"), Qt::CaseInsensitive)) {
        stem.chop(4);
    }
    const QString newExt = QString::fromUtf8(Core::Io::formatPrimaryExtension(currentTargetFormat()));
    if (!newExt.isEmpty()) {
        const QString updated = QDir(fi.absolutePath()).filePath(stem + newExt);
        m_dstPathEdit->setText(QDir::toNativeSeparators(updated));
    }
}

void MeshInterconversionDialog::browseSourceFile() {
    const QString filter = m_catalog.openDialogFilter(true);
    const QString chosen = QFileDialog::getOpenFileName(
        this,
        tr("Select Source 3D Mesh File"),
        m_lastDirectory,
        filter);
    if (chosen.isEmpty()) {
        return;
    }
    m_lastDirectory = QFileInfo(chosen).absolutePath();
    m_srcPathEdit->setText(QDir::toNativeSeparators(chosen));
    sniffSourceFile(chosen);
}

void MeshInterconversionDialog::browseDestinationFile() {
    const MarcMeshFormat dstFmt = currentTargetFormat();
    const Infrastructure::MeshFormatInfoDto* fmtInfo = m_catalog.findFormat(dstFmt);
    const QString primaryExt = fmtInfo ? fmtInfo->primaryExtension
                                       : QString::fromUtf8(Core::Io::formatPrimaryExtension(dstFmt));
    const QString filter = (fmtInfo && !fmtInfo->dialogFilter.isEmpty())
                               ? (fmtInfo->dialogFilter + QStringLiteral(";;All Files (*)"))
                               : QStringLiteral("All Files (*)");

    QString startPath = m_dstPathEdit->text().trimmed();
    if (startPath.isEmpty()) {
        const QString baseDir = m_lastDirectory.isEmpty() ? QDir::currentPath() : m_lastDirectory;
        startPath = QDir(baseDir).filePath(QStringLiteral("output") + primaryExt);
    }

    QString chosen = QFileDialog::getSaveFileName(
        this,
        tr("Save Converted 3D Mesh As"),
        startPath,
        filter);
    if (chosen.isEmpty()) {
        return;
    }

    if (QFileInfo(chosen).suffix().isEmpty() && !primaryExt.isEmpty()) {
        chosen += primaryExt;
    }
    m_lastDirectory = QFileInfo(chosen).absolutePath();
    m_dstPathEdit->setText(QDir::toNativeSeparators(chosen));
    // Native Save dialog already prompted for overwrite confirmation if file existed
    m_chkOverwrite->setChecked(true);
}

void MeshInterconversionDialog::setRunningUiState(bool running) {
    m_sourceFileGroup->setEnabled(!running);
    m_dstFormatCombo->setEnabled(!running);
    m_dstPathEdit->setEnabled(!running);
    m_dstBrowseBtn->setEnabled(!running);
    m_stlEncodingCombo->setEnabled(!running);
    if (m_chkAmfCompressed) {
        m_chkAmfCompressed->setEnabled(!running &&
                                       m_catalog.hasCapability(MARC_MESH_FORMAT_AMF, MARC_FMT_CAP_COMPRESSED));
    }
    m_povMeshSyntaxCombo->setEnabled(!running);
    m_povAxisCombo->setEnabled(!running);
    m_unitPresetCombo->setEnabled(!running);
    m_unitCustomSpin->setEnabled(!running);
    m_chkBakeWorldTrafo->setEnabled(!running);
    m_chkRepairMesh->setEnabled(!running);
    m_chkCenterXy->setEnabled(!running);
    m_chkDropZ0->setEnabled(!running);
    m_chkOverwrite->setEnabled(!running);
    m_chkCreateDirs->setEnabled(!running);

    m_runBtn->setEnabled(!running);
    m_cancelBtn->setEnabled(running);
}

void MeshInterconversionDialog::appendDiagnosticEntry(const Infrastructure::IoDiagnosticEntry& diag) {
    const bool dark = ThemeManager::instance().isDark();
    QString color = dark ? QStringLiteral("#38BDF8") : QStringLiteral("#0284C7");
    QString badge = QStringLiteral("INFO");
    if (diag.severity >= 2) {
        color = dark ? QStringLiteral("#F87171") : QStringLiteral("#DC2626");
        badge = QStringLiteral("ERROR");
    } else if (diag.severity == 1) {
        color = dark ? QStringLiteral("#FBBF24") : QStringLiteral("#B45309");
        badge = QStringLiteral("WARN");
    }
    m_diagnosticsLog->append(
        QString("<span style='color:%1; font-weight:600;'>[%2 — %3]</span> %4")
            .arg(color, badge, diag.codeName.toHtmlEscaped(), diag.message.toHtmlEscaped()));
}

void MeshInterconversionDialog::startOperation() {
    if (!m_apiService || !m_workerThread.isNull()) {
        return;
    }

    QString dstPath = m_dstPathEdit->text().trimmed();
    if (dstPath.isEmpty()) {
        QMessageBox::warning(this, tr("Destination Required"), tr("Please specify a destination output file path."));
        return;
    }

    const MarcMeshFormat dstFmt = currentTargetFormat();
    const QString primaryExt = QString::fromUtf8(Core::Io::formatPrimaryExtension(dstFmt));
    if (QFileInfo(dstPath).suffix().isEmpty() && !primaryExt.isEmpty()) {
        dstPath += primaryExt;
        m_dstPathEdit->setText(QDir::toNativeSeparators(dstPath));
    }

    QString srcPath;
    if (m_mode == Mode::FileToFile) {
        srcPath = m_srcPathEdit->text().trimmed();
        if (srcPath.isEmpty() || !QFileInfo::exists(srcPath)) {
            QMessageBox::warning(this, tr("Source File Required"),
                                 tr("Please select an existing source 3D mesh file."));
            return;
        }
        if (QDir::cleanPath(QFileInfo(srcPath).absoluteFilePath())
                .compare(QDir::cleanPath(QFileInfo(dstPath).absoluteFilePath()), Qt::CaseInsensitive) == 0) {
            QMessageBox::warning(this, tr("Identical Source and Destination"),
                                 tr("Destination file path must differ from the source file path."));
            return;
        }
    }

    if (QFileInfo::exists(dstPath) && !m_chkOverwrite->isChecked()) {
        const auto ans = QMessageBox::question(
            this,
            tr("Confirm Overwrite"),
            tr("Destination file already exists:\n%1\n\nOverwrite it atomically?").arg(dstPath),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (ans != QMessageBox::Yes) {
            return;
        }
        m_chkOverwrite->setChecked(true);
    }

    m_summaryGroup->setVisible(false);
    m_diagnosticsLog->clear();
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_stageStatusLabel->setText(tr("Starting ABI v2.2 conversion pipeline..."));
    setRunningUiState(true);

    const bool isExportMode = (m_mode == Mode::ExportLoadedModel);
    Infrastructure::MeshConvertRequest fileReq;
    Infrastructure::LoadedModelExportRequest exportReq = m_exportSeed;

    if (!isExportMode) {
        fileReq.inputPath = srcPath;
        fileReq.outputPath = dstPath;
        fileReq.srcFormat = currentSourceFormatOption();
        fileReq.dstFormat = dstFmt;
        fileReq.flags = currentConvertFlags();
        fileReq.povAxisMode = currentPovAxisMode();
        fileReq.unitScaleOverride = currentUnitScaleOverride();
    } else {
        exportReq.outputPath = dstPath;
        exportReq.dstFormat = dstFmt;
        exportReq.flags = currentConvertFlags();
        exportReq.povAxisMode = currentPovAxisMode();
        exportReq.unitScaleOverride = currentUnitScaleOverride();
    }

    Infrastructure::MarcApiService* api = m_apiService;
    QPointer<MeshInterconversionDialog> self(this);

    QThread* thread = QThread::create([self, api, isExportMode, fileReq, exportReq]() {
        auto onProg = [self](const Infrastructure::IoProgressUpdate& upd) {
            if (!self) return;
            QMetaObject::invokeMethod(self.data(), [self, upd]() {
                if (!self) return;
                if (upd.percent >= 0 && upd.percent <= 100) {
                    self->m_progressBar->setRange(0, 100);
                    self->m_progressBar->setValue(upd.percent);
                } else {
                    self->m_progressBar->setRange(0, 0);
                }
                QString line = upd.stageLabel;
                if (upd.itemsTotal > 0) {
                    line += QString(" (%1 / %2)").arg(upd.itemsProcessed).arg(upd.itemsTotal);
                }
                if (!upd.message.isEmpty()) {
                    line += QStringLiteral(" — ") + upd.message;
                }
                self->m_stageStatusLabel->setText(line);
            }, Qt::QueuedConnection);
        };

        auto onDiag = [self](const Infrastructure::IoDiagnosticEntry& diag) {
            if (!self) return;
            QMetaObject::invokeMethod(self.data(), [self, diag]() {
                if (self) {
                    self->appendDiagnosticEntry(diag);
                }
            }, Qt::QueuedConnection);
        };

        Infrastructure::MeshConvertOutcome outcome =
            isExportMode ? api->runExportLoadedModelJob(exportReq, onProg, onDiag)
                         : api->runConvertFileJob(fileReq, onProg, onDiag);

        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, outcome = std::move(outcome)]() {
            if (self) {
                self->applyCompletionOutcome(outcome);
            }
        }, Qt::QueuedConnection);
    });

    m_workerThread = thread;
    connect(thread, &QThread::finished, this, [this, thread]() {
        if (m_workerThread == thread) {
            m_workerThread.clear();
        }
        setRunningUiState(false);
        thread->deleteLater();
    });
    thread->start();
}

void MeshInterconversionDialog::applyCompletionOutcome(const Infrastructure::MeshConvertOutcome& outcome) {
    m_progressBar->setRange(0, 100);
    if (outcome.cancelled) {
        m_progressBar->setValue(0);
        m_stageStatusLabel->setText(tr("Conversion cancelled cleanly by user (existing files untouched)."));
        emit logMessage(tr("-Mesh conversion cancelled by user."));
        return;
    }

    if (!outcome.succeeded) {
        m_progressBar->setValue(0);
        m_stageStatusLabel->setText(tr("Failed: %1").arg(outcome.errorMessage));
        emit logMessage(QString("-Mesh conversion failed: %1").arg(outcome.errorMessage));
        QMessageBox::warning(this, tr("Mesh Conversion Failed"), outcome.errorMessage);
        return;
    }

    m_progressBar->setValue(100);
    m_stageStatusLabel->setText(tr("Completed successfully in %1 ms.").arg(outcome.elapsedMs, 0, 'f', 1));

    m_lastResolvedOutputPath = outcome.resolvedOutputPath.isEmpty()
                                   ? m_dstPathEdit->text().trimmed()
                                   : outcome.resolvedOutputPath;

    const double sx = std::max(0.0, outcome.bboxMax[0] - outcome.bboxMin[0]);
    const double sy = std::max(0.0, outcome.bboxMax[1] - outcome.bboxMin[1]);
    const double sz = std::max(0.0, outcome.bboxMax[2] - outcome.bboxMin[2]);
    const double kb = static_cast<double>(outcome.outputBytes) / 1024.0;
    const QString sizeStr = (kb >= 1024.0)
                                ? QString("%1 MB").arg(kb / 1024.0, 0, 'f', 2)
                                : QString("%1 KB").arg(kb, 0, 'f', 1);

    m_summaryMetricsLabel->setText(
        tr("<b>%1 → %2</b> &nbsp;|&nbsp; Elapsed: <b>%3 ms</b> &nbsp;|&nbsp; Size: <b>%4</b> &nbsp;|&nbsp; Warnings: <b>%5</b><br>"
           "Vertices: <b>%6</b> &nbsp;|&nbsp; Triangles: <b>%7</b> &nbsp;|&nbsp; Objects: <b>%8</b> &nbsp;|&nbsp; Units: <b>%9 → %10</b><br>"
           "Output AABB: <b>%11 × %12 × %13 mm</b><br>"
           "Saved File: <code>%14</code>")
            .arg(QString::fromUtf8(Core::Io::formatShortName(outcome.resolvedSrcFormat)))
            .arg(QString::fromUtf8(Core::Io::formatShortName(outcome.resolvedDstFormat)))
            .arg(outcome.elapsedMs, 0, 'f', 1)
            .arg(sizeStr)
            .arg(outcome.warningCount)
            .arg(outcome.vertexCount)
            .arg(outcome.triangleCount)
            .arg(outcome.objectCount)
            .arg(outcome.inputUnit.isEmpty() ? QStringLiteral("mm") : outcome.inputUnit.toHtmlEscaped())
            .arg(outcome.outputUnit.isEmpty() ? QStringLiteral("millimeter") : outcome.outputUnit.toHtmlEscaped())
            .arg(sx, 0, 'f', 2)
            .arg(sy, 0, 'f', 2)
            .arg(sz, 0, 'f', 2)
            .arg(m_lastResolvedOutputPath.toHtmlEscaped()));
    m_summaryGroup->setVisible(true);

    emit logMessage(
        tr("-Mesh Exported [%1 -> %2]: '%3' (%4 triangles, %5, %6 ms)")
            .arg(QString::fromUtf8(Core::Io::formatShortName(outcome.resolvedSrcFormat)))
            .arg(QString::fromUtf8(Core::Io::formatShortName(outcome.resolvedDstFormat)))
            .arg(QFileInfo(m_lastResolvedOutputPath).fileName())
            .arg(outcome.triangleCount)
            .arg(sizeStr)
            .arg(outcome.elapsedMs, 0, 'f', 1));
}

void MeshInterconversionDialog::cancelAndJoinWorker() {
    if (QThread* thread = m_workerThread.data()) {
        QObject::disconnect(thread, nullptr, this, nullptr);
        m_workerThread.clear();
        if (m_apiService) {
            m_apiService->cancelActiveOperation();
        }
        if (thread->isRunning()) {
            thread->requestInterruption();
            thread->wait();
        }
        delete thread;
        setRunningUiState(false);
    }
}

void MeshInterconversionDialog::closeEvent(QCloseEvent* event) {
    cancelAndJoinWorker();
    QDialog::closeEvent(event);
}

void MeshInterconversionDialog::reject() {
    cancelAndJoinWorker();
    QDialog::reject();
}

} // namespace Presentation
} // namespace MarcSLM
