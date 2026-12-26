#include "LayerPreviewWindow.hpp"
#include "../../core/svg/SvgLayerParser.hpp"

#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QMetaObject>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace MarcSLM {
namespace Presentation {

namespace {

int countSvgFilesFast(const QString& dirPath) {
    QDir dir(dirPath);
    if (!dir.exists()) return 0;
    const QStringList entries = dir.entryList(QStringList{QStringLiteral("*.svg")}, QDir::Files | QDir::Readable);
    return static_cast<int>(entries.size());
}

} // namespace

LayerPreviewWindow::LayerPreviewWindow(QWidget* parent)
    : QWidget(parent, Qt::Window)
    , m_animTimer(new QTimer(this))
{
    setWindowTitle(tr("MarcSLM — Layer & Scan-Vector Inspector"));
    resize(1340, 840);
    setMinimumSize(960, 620);

    setupUi();
    applyWindowStylesheet();
    updateLegendSwatches();

    connect(m_animTimer, &QTimer::timeout, this, &LayerPreviewWindow::onAnimationTick);
}

LayerPreviewWindow::~LayerPreviewWindow() {
    if (m_animTimer) {
        m_animTimer->stop();
    }
    cancelWireframeWorkerAndWait();
}

void LayerPreviewWindow::closeEvent(QCloseEvent* event) {
    stopAndResetAnimation();
    cancelWireframeWorkerAndWait();
    QWidget::closeEvent(event);
}

void LayerPreviewWindow::setupUi() {
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // =========================================================================
    // 1. TOP BAR: Readily Available Layers Folder Bar
    // =========================================================================
    auto* folderBar = new QFrame(this);
    folderBar->setObjectName(QStringLiteral("folderBar"));
    auto* folderLayout = new QHBoxLayout(folderBar);
    folderLayout->setContentsMargins(12, 8, 12, 6);
    folderLayout->setSpacing(8);

    auto* lblFolder = new QLabel(tr("Layers Folder:"), folderBar);
    lblFolder->setObjectName(QStringLiteral("barSectionLabel"));
    folderLayout->addWidget(lblFolder);

    m_folderCombo = new QComboBox(folderBar);
    m_folderCombo->setEditable(true);
    m_folderCombo->setMinimumWidth(340);
    m_folderCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_folderCombo->setInsertPolicy(QComboBox::NoInsert);
    m_folderCombo->setToolTip(tr("Active sliced SVG Layers directory (select a detected run or paste any folder path)"));
    folderLayout->addWidget(m_folderCombo, 1);

    m_btnBrowseFolder = new QPushButton(tr("Browse..."), folderBar);
    m_btnBrowseFolder->setToolTip(tr("Choose another directory containing sliced .svg layer files"));
    folderLayout->addWidget(m_btnBrowseFolder);

    m_btnRefreshFolder = new QPushButton(tr("Refresh"), folderBar);
    m_btnRefreshFolder->setToolTip(tr("Reload .svg files from the active Layers folder (F5)"));
    folderLayout->addWidget(m_btnRefreshFolder);

    m_btnOpenExplorer = new QPushButton(tr("Open Folder"), folderBar);
    m_btnOpenExplorer->setToolTip(tr("Open the active Layers folder in Windows File Explorer"));
    folderLayout->addWidget(m_btnOpenExplorer);

    rootLayout->addWidget(folderBar);

    // =========================================================================
    // 2. ACTION TOOLBAR: View Mode | 2D to 3D | Animate 3D | Display Toggles
    // =========================================================================
    auto* actionBar = new QFrame(this);
    actionBar->setObjectName(QStringLiteral("actionBar"));
    auto* actionLayout = new QHBoxLayout(actionBar);
    actionLayout->setContentsMargins(12, 6, 12, 8);
    actionLayout->setSpacing(8);

    m_viewModeGroup = new QButtonGroup(this);
    m_viewModeGroup->setExclusive(true);

    m_btnView2D = new QPushButton(tr("2D View"), actionBar);
    m_btnView2D->setCheckable(true);
    m_btnView2D->setChecked(true);
    m_btnView2D->setObjectName(QStringLiteral("modeBtn"));
    m_viewModeGroup->addButton(m_btnView2D, static_cast<int>(ViewMode::View2D));
    actionLayout->addWidget(m_btnView2D);

    m_btnViewSplit = new QPushButton(tr("Split 2D + 3D"), actionBar);
    m_btnViewSplit->setCheckable(true);
    m_btnViewSplit->setObjectName(QStringLiteral("modeBtn"));
    m_viewModeGroup->addButton(m_btnViewSplit, static_cast<int>(ViewMode::SplitView));
    actionLayout->addWidget(m_btnViewSplit);

    m_btnView3D = new QPushButton(tr("3D View"), actionBar);
    m_btnView3D->setCheckable(true);
    m_btnView3D->setObjectName(QStringLiteral("modeBtn"));
    m_viewModeGroup->addButton(m_btnView3D, static_cast<int>(ViewMode::View3D));
    actionLayout->addWidget(m_btnView3D);

    auto makeSep = [actionBar]() {
        auto* sep = new QFrame(actionBar);
        sep->setFrameShape(QFrame::VLine);
        sep->setObjectName(QStringLiteral("vSep"));
        return sep;
    };
    actionLayout->addWidget(makeSep());

    m_btnBuild3D = new QPushButton(tr("2D to 3D"), actionBar);
    m_btnBuild3D->setObjectName(QStringLiteral("primaryBtn"));
    m_btnBuild3D->setToolTip(tr("Extract outermost part perimeters from all SVG layers and stack into a 3D VTK wireframe"));
    actionLayout->addWidget(m_btnBuild3D);

    m_btnAnimate3D = new QPushButton(tr("Animate 3D"), actionBar);
    m_btnAnimate3D->setObjectName(QStringLiteral("accentBtn"));
    m_btnAnimate3D->setToolTip(tr("Animate the reconstructed 3D wireframe layer-by-layer from bottom to top (Space)"));
    actionLayout->addWidget(m_btnAnimate3D);

    m_btnStopAnim = new QPushButton(tr("Reset"), actionBar);
    m_btnStopAnim->setEnabled(false);
    m_btnStopAnim->setToolTip(tr("Stop animation and reveal all reconstructed 3D layers"));
    actionLayout->addWidget(m_btnStopAnim);

    auto* lblSpeed = new QLabel(tr("Speed:"), actionBar);
    actionLayout->addWidget(lblSpeed);

    m_cmbAnimSpeed = new QComboBox(actionBar);
    m_cmbAnimSpeed->addItem(tr("5 layers/s"), 5);
    m_cmbAnimSpeed->addItem(tr("10 layers/s"), 10);
    m_cmbAnimSpeed->addItem(tr("20 layers/s"), 20);
    m_cmbAnimSpeed->addItem(tr("40 layers/s"), 40);
    m_cmbAnimSpeed->addItem(tr("60 layers/s"), 60);
    m_cmbAnimSpeed->setCurrentIndex(2); // 20 layers/s
    actionLayout->addWidget(m_cmbAnimSpeed);

    m_chkAnimLoop = new QCheckBox(tr("Loop"), actionBar);
    m_chkAnimLoop->setChecked(false);
    actionLayout->addWidget(m_chkAnimLoop);

    m_buildProgressBar = new QProgressBar(actionBar);
    m_buildProgressBar->setMinimumWidth(130);
    m_buildProgressBar->setMaximumWidth(180);
    m_buildProgressBar->setTextVisible(true);
    m_buildProgressBar->setVisible(false);
    actionLayout->addWidget(m_buildProgressBar);

    actionLayout->addStretch(1);

    m_chkDarkTheme = new QCheckBox(tr("Dark Canvas"), actionBar);
    m_chkDarkTheme->setChecked(true);
    m_chkDarkTheme->setToolTip(tr("Toggle dark slate vs. light blueprint background"));
    actionLayout->addWidget(m_chkDarkTheme);

    m_chkCosmeticStrokes = new QCheckBox(tr("Crisp 1px Lines"), actionBar);
    m_chkCosmeticStrokes->setChecked(true);
    m_chkCosmeticStrokes->setToolTip(tr("Checked: constant screen-width razor-sharp vectors at all zoom levels.\n"
                                        "Unchecked: true physical laser stroke width (mm) at high magnification."));
    actionLayout->addWidget(m_chkCosmeticStrokes);

    m_chkOnionSkin = new QCheckBox(tr("Onion-Skin"), actionBar);
    m_chkOnionSkin->setChecked(false);
    m_chkOnionSkin->setToolTip(tr("Overlay previous layer (N-1) ghost to inspect hatch rotation and overhang progression"));
    actionLayout->addWidget(m_chkOnionSkin);

    m_btnToggleInspector = new QPushButton(tr("Inspector"), actionBar);
    m_btnToggleInspector->setCheckable(true);
    m_btnToggleInspector->setChecked(true);
    actionLayout->addWidget(m_btnToggleInspector);

    rootLayout->addWidget(actionBar);

    // =========================================================================
    // 3. CENTER WORKSPACE: [ 2D Vector Canvas | VTK 3D Wireframe ] + Inspector
    // =========================================================================
    auto* centerWrap = new QWidget(this);
    auto* centerLayout = new QHBoxLayout(centerWrap);
    centerLayout->setContentsMargins(0, 0, 0, 0);
    centerLayout->setSpacing(0);

    m_mainSplitter = new QSplitter(Qt::Horizontal, centerWrap);
    m_mainSplitter->setChildrenCollapsible(false);

    // 3a. 2D SVG Vector Canvas
    m_canvas2D = new SvgVectorCanvasWidget(m_mainSplitter);
    m_mainSplitter->addWidget(m_canvas2D);

    // 3b. 3D VTK Wireframe Pane (with compact camera & shading bar)
    m_pane3D = new QWidget(m_mainSplitter);
    auto* pane3DLayout = new QVBoxLayout(m_pane3D);
    pane3DLayout->setContentsMargins(0, 0, 0, 0);
    pane3DLayout->setSpacing(0);

    auto* camBar = new QFrame(m_pane3D);
    camBar->setObjectName(QStringLiteral("camBar3D"));
    auto* camLayout = new QHBoxLayout(camBar);
    camLayout->setContentsMargins(8, 4, 8, 4);
    camLayout->setSpacing(5);

    auto addCamBtn = [&](const QString& label, Infrastructure::LayerWireframeViewport::CameraPreset preset) {
        auto* btn = new QPushButton(label, camBar);
        btn->setObjectName(QStringLiteral("camBtn"));
        connect(btn, &QPushButton::clicked, this, [this, preset]() {
            if (m_viewport3D) m_viewport3D->setCameraPreset(preset);
        });
        camLayout->addWidget(btn);
    };
    addCamBtn(tr("Iso"),   Infrastructure::LayerWireframeViewport::CameraPreset::Isometric);
    addCamBtn(tr("Top"),   Infrastructure::LayerWireframeViewport::CameraPreset::Top);
    addCamBtn(tr("Front"), Infrastructure::LayerWireframeViewport::CameraPreset::Front);
    addCamBtn(tr("Right"), Infrastructure::LayerWireframeViewport::CameraPreset::Right);

    auto* btnFit3D = new QPushButton(tr("Fit 3D"), camBar);
    btnFit3D->setObjectName(QStringLiteral("camBtn"));
    connect(btnFit3D, &QPushButton::clicked, this, [this]() {
        if (m_viewport3D) m_viewport3D->fitAll();
    });
    camLayout->addWidget(btnFit3D);

    camLayout->addStretch(1);

    m_cmbColorMode3D = new QComboBox(camBar);
    m_cmbColorMode3D->addItem(tr("Z-Height LUT"));
    m_cmbColorMode3D->addItem(tr("Uniform Cyan"));
    camLayout->addWidget(m_cmbColorMode3D);

    m_chkBuildPlane3D = new QCheckBox(tr("Build Plane"), camBar);
    m_chkBuildPlane3D->setChecked(true);
    camLayout->addWidget(m_chkBuildPlane3D);

    m_chkTurntable3D = new QCheckBox(tr("Orbit"), camBar);
    m_chkTurntable3D->setChecked(false);
    m_chkTurntable3D->setToolTip(tr("Gentle camera orbit during Animate 3D (auto-pauses on mouse click)"));
    camLayout->addWidget(m_chkTurntable3D);

    pane3DLayout->addWidget(camBar);

    m_viewport3D = new Infrastructure::LayerWireframeViewport(m_pane3D);
    pane3DLayout->addWidget(m_viewport3D, 1);

    m_mainSplitter->addWidget(m_pane3D);
    m_mainSplitter->setStretchFactor(0, 1);
    m_mainSplitter->setStretchFactor(1, 1);

    // Default to 2D View on launch (auto-switches to Split View on 2D-to-3D / Animate 3D)
    m_pane3D->setVisible(false);

    centerLayout->addWidget(m_mainSplitter, 1);

    // 3c. Collapsible Right Inspector & Scan-Vector Legend Panel
    auto* inspectorScroll = new QScrollArea(centerWrap);
    inspectorScroll->setObjectName(QStringLiteral("inspectorScroll"));
    inspectorScroll->setWidgetResizable(true);
    inspectorScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    inspectorScroll->setFixedWidth(282);

    auto* inspectorInner = new QWidget(inspectorScroll);
    inspectorInner->setObjectName(QStringLiteral("inspectorInner"));
    auto* inspLayout = new QVBoxLayout(inspectorInner);
    inspLayout->setContentsMargins(10, 10, 10, 10);
    inspLayout->setSpacing(10);

    // Group 1: Scan Vector Legend & Filters
    auto* grpLegend = new QGroupBox(tr("Scan Vector Groups"), inspectorInner);
    auto* legendVBox = new QVBoxLayout(grpLegend);
    legendVBox->setContentsMargins(8, 10, 8, 8);
    legendVBox->setSpacing(5);

    auto* filterRow = new QHBoxLayout();
    filterRow->setSpacing(4);
    auto* btnAllGroups = new QPushButton(tr("All"), grpLegend);
    auto* btnContoursOnly = new QPushButton(tr("Contours"), grpLegend);
    auto* btnPartOnly = new QPushButton(tr("Part Only"), grpLegend);
    btnAllGroups->setObjectName(QStringLiteral("miniBtn"));
    btnContoursOnly->setObjectName(QStringLiteral("miniBtn"));
    btnPartOnly->setObjectName(QStringLiteral("miniBtn"));
    filterRow->addWidget(btnAllGroups);
    filterRow->addWidget(btnContoursOnly);
    filterRow->addWidget(btnPartOnly);
    legendVBox->addLayout(filterRow);

    auto* legendGrid = new QGridLayout();
    legendGrid->setHorizontalSpacing(6);
    legendGrid->setVerticalSpacing(4);

    for (std::size_t g = 0; g < Svg::kScanVectorGroupCount; ++g) {
        const auto grp = static_cast<Svg::ScanVectorGroup>(g);
        auto* swatch = new QLabel(grpLegend);
        swatch->setFixedSize(13, 13);
        m_groupSwatches[g] = swatch;

        auto* chk = new QCheckBox(QString::fromUtf8(Svg::scanVectorGroupDisplayName(grp)), grpLegend);
        chk->setChecked(true);
        m_groupChecks[g] = chk;

        auto* cnt = new QLabel(QStringLiteral("0"), grpLegend);
        cnt->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        cnt->setObjectName(QStringLiteral("countBadge"));
        m_groupCounts[g] = cnt;

        const int row = static_cast<int>(g);
        legendGrid->addWidget(swatch, row, 0);
        legendGrid->addWidget(chk, row, 1);
        legendGrid->addWidget(cnt, row, 2);

        connect(chk, &QCheckBox::toggled, this, [this, grp](bool checked) {
            if (m_canvas2D) m_canvas2D->setGroupVisible(grp, checked);
        });
    }
    legendGrid->setColumnStretch(1, 1);
    legendVBox->addLayout(legendGrid);
    inspLayout->addWidget(grpLegend);

    connect(btnAllGroups, &QPushButton::clicked, this, [this]() {
        for (QCheckBox* chk : m_groupChecks) {
            if (chk) chk->setChecked(true);
        }
    });
    connect(btnContoursOnly, &QPushButton::clicked, this, [this]() {
        for (std::size_t g = 0; g < Svg::kScanVectorGroupCount; ++g) {
            const auto grp = static_cast<Svg::ScanVectorGroup>(g);
            const bool keep = (grp == Svg::ScanVectorGroup::CoreContourVolume ||
                               grp == Svg::ScanVectorGroup::CoreContourOverhang ||
                               grp == Svg::ScanVectorGroup::SupportContour);
            if (m_groupChecks[g]) m_groupChecks[g]->setChecked(keep);
        }
    });
    connect(btnPartOnly, &QPushButton::clicked, this, [this]() {
        for (std::size_t g = 0; g < Svg::kScanVectorGroupCount; ++g) {
            const auto grp = static_cast<Svg::ScanVectorGroup>(g);
            const bool keep = (grp != Svg::ScanVectorGroup::SupportContour &&
                               grp != Svg::ScanVectorGroup::SupportHatch);
            if (m_groupChecks[g]) m_groupChecks[g]->setChecked(keep);
        }
    });

    // Group 2: Current Layer Telemetry
    auto* grpStats = new QGroupBox(tr("Current Layer Telemetry"), inspectorInner);
    auto* statsGrid = new QGridLayout(grpStats);
    statsGrid->setContentsMargins(8, 10, 8, 8);
    statsGrid->setHorizontalSpacing(8);
    statsGrid->setVerticalSpacing(5);

    auto addStatRow = [&](int row, const QString& label, QLabel*& outVal) {
        auto* k = new QLabel(label, grpStats);
        k->setObjectName(QStringLiteral("statKey"));
        outVal = new QLabel(QStringLiteral("—"), grpStats);
        outVal->setObjectName(QStringLiteral("statVal"));
        statsGrid->addWidget(k, row, 0);
        statsGrid->addWidget(outVal, row, 1);
    };
    addStatRow(0, tr("File:"), m_lblStatFile);
    addStatRow(1, tr("Z Height:"), m_lblStatZ);
    addStatRow(2, tr("Vectors:"), m_lblStatSegments);
    addStatRow(3, tr("XY Footprint:"), m_lblStatBounds);
    statsGrid->setColumnStretch(1, 1);
    inspLayout->addWidget(grpStats);

    // Group 3: 3D Wireframe Options
    auto* grp3DOpts = new QGroupBox(tr("3D Wireframe Reconstruction"), inspectorInner);
    auto* optsLayout = new QVBoxLayout(grp3DOpts);
    optsLayout->setContentsMargins(8, 10, 8, 8);
    optsLayout->setSpacing(6);

    auto* zRow = new QHBoxLayout();
    zRow->addWidget(new QLabel(tr("Layer Z-Step:"), grp3DOpts));
    m_spinZStep = new QDoubleSpinBox(grp3DOpts);
    m_spinZStep->setRange(0.005, 5.000);
    m_spinZStep->setDecimals(3);
    m_spinZStep->setSingleStep(0.010);
    m_spinZStep->setSuffix(QStringLiteral(" mm"));
    m_spinZStep->setValue(m_layerThicknessMm);
    m_spinZStep->setToolTip(tr("Physical Z spacing per layer (synced from global layer_thickness; editable live)"));
    zRow->addWidget(m_spinZStep, 1);
    optsLayout->addLayout(zRow);

    m_chkIncludeSupports3D = new QCheckBox(tr("Include Support Contours"), grp3DOpts);
    m_chkIncludeSupports3D->setChecked(false);
    m_chkIncludeSupports3D->setToolTip(tr("Include navy support outlines alongside the part outer perimeter"));
    optsLayout->addWidget(m_chkIncludeSupports3D);

    m_chkIncludeHoles3D = new QCheckBox(tr("Include Internal Holes"), grp3DOpts);
    m_chkIncludeHoles3D->setChecked(false);
    m_chkIncludeHoles3D->setToolTip(tr("Include nested internal hole boundaries (depth >= 1) in addition to outer rims"));
    optsLayout->addWidget(m_chkIncludeHoles3D);

    m_btnRebuild3D = new QPushButton(tr("Rebuild 3D Wireframe"), grp3DOpts);
    optsLayout->addWidget(m_btnRebuild3D);

    m_lblWireframeSummary = new QLabel(tr("3D Wireframe: Not built yet"), grp3DOpts);
    m_lblWireframeSummary->setWordWrap(true);
    m_lblWireframeSummary->setObjectName(QStringLiteral("statKey"));
    optsLayout->addWidget(m_lblWireframeSummary);

    inspLayout->addWidget(grp3DOpts);
    inspLayout->addStretch(1);

    inspectorScroll->setWidget(inspectorInner);
    m_inspectorPanel = inspectorScroll;
    centerLayout->addWidget(m_inspectorPanel);

    rootLayout->addWidget(centerWrap, 1);

    // =========================================================================
    // 4. BOTTOM NAVIGATION & ZOOM DOCK
    // =========================================================================
    auto* bottomDock = new QFrame(this);
    bottomDock->setObjectName(QStringLiteral("bottomDock"));
    auto* bottomVBox = new QVBoxLayout(bottomDock);
    bottomVBox->setContentsMargins(12, 6, 12, 8);
    bottomVBox->setSpacing(6);

    // Row 4a: Layer Slider + Spinbox + Z Readout
    auto* layerRow = new QHBoxLayout();
    layerRow->setSpacing(6);

    m_btnPlay2D = new QPushButton(tr("Play 2D"), bottomDock);
    m_btnPlay2D->setToolTip(tr("Step automatically through 2D SVG layers"));
    layerRow->addWidget(m_btnPlay2D);

    m_btnFirstLayer = new QPushButton(QStringLiteral("|<"), bottomDock);
    m_btnFirstLayer->setFixedWidth(30);
    m_btnFirstLayer->setToolTip(tr("First Layer (Home)"));
    layerRow->addWidget(m_btnFirstLayer);

    m_btnPrevLayer = new QPushButton(QStringLiteral("<"), bottomDock);
    m_btnPrevLayer->setFixedWidth(30);
    m_btnPrevLayer->setToolTip(tr("Previous Layer (Down / Left)"));
    layerRow->addWidget(m_btnPrevLayer);

    m_layerSlider = new QSlider(Qt::Horizontal, bottomDock);
    m_layerSlider->setRange(0, 0);
    m_layerSlider->setEnabled(false);
    layerRow->addWidget(m_layerSlider, 1);

    m_btnNextLayer = new QPushButton(QStringLiteral(">"), bottomDock);
    m_btnNextLayer->setFixedWidth(30);
    m_btnNextLayer->setToolTip(tr("Next Layer (Up / Right)"));
    layerRow->addWidget(m_btnNextLayer);

    m_btnLastLayer = new QPushButton(QStringLiteral(">|"), bottomDock);
    m_btnLastLayer->setFixedWidth(30);
    m_btnLastLayer->setToolTip(tr("Last Layer (End)"));
    layerRow->addWidget(m_btnLastLayer);

    auto* lblLayerTitle = new QLabel(tr("Layer:"), bottomDock);
    layerRow->addWidget(lblLayerTitle);

    m_layerSpin = new QSpinBox(bottomDock);
    m_layerSpin->setRange(0, 0);
    m_layerSpin->setEnabled(false);
    m_layerSpin->setMinimumWidth(68);
    layerRow->addWidget(m_layerSpin);

    m_lblLayerTotal = new QLabel(QStringLiteral("/ 0"), bottomDock);
    layerRow->addWidget(m_lblLayerTotal);

    m_lblZReadout = new QLabel(QStringLiteral("Z: 0.000 mm"), bottomDock);
    m_lblZReadout->setObjectName(QStringLiteral("pillBadge"));
    m_lblZReadout->setMinimumWidth(104);
    m_lblZReadout->setAlignment(Qt::AlignCenter);
    layerRow->addWidget(m_lblZReadout);

    m_lblFileNameBadge = new QLabel(QStringLiteral("—"), bottomDock);
    m_lblFileNameBadge->setObjectName(QStringLiteral("fileBadge"));
    m_lblFileNameBadge->setMinimumWidth(115);
    layerRow->addWidget(m_lblFileNameBadge);

    bottomVBox->addLayout(layerRow);

    // Row 4b: Fluid Logarithmic Zoom Slider + Fit Controls + Cursor (X, Y) Readout
    auto* zoomRow = new QHBoxLayout();
    zoomRow->setSpacing(6);

    auto* lblZoom = new QLabel(tr("2D Zoom:"), bottomDock);
    zoomRow->addWidget(lblZoom);

    m_btnZoomOut = new QPushButton(QStringLiteral("-"), bottomDock);
    m_btnZoomOut->setFixedWidth(28);
    zoomRow->addWidget(m_btnZoomOut);

    m_zoomSlider = new QSlider(Qt::Horizontal, bottomDock);
    m_zoomSlider->setRange(0, SvgVectorCanvasWidget::kSliderResolution);
    m_zoomSlider->setValue(SvgVectorCanvasWidget::zoomToSliderValue(1.0));
    m_zoomSlider->setMaximumWidth(280);
    m_zoomSlider->setToolTip(tr("Logarithmic zoom from 10% up to 50,000% (500x) synchronized with cursor wheel zoom"));
    zoomRow->addWidget(m_zoomSlider);

    m_btnZoomIn = new QPushButton(QStringLiteral("+"), bottomDock);
    m_btnZoomIn->setFixedWidth(28);
    zoomRow->addWidget(m_btnZoomIn);

    m_lblZoomPercent = new QLabel(QStringLiteral("100%"), bottomDock);
    m_lblZoomPercent->setObjectName(QStringLiteral("pillBadge"));
    m_lblZoomPercent->setMinimumWidth(72);
    m_lblZoomPercent->setAlignment(Qt::AlignCenter);
    zoomRow->addWidget(m_lblZoomPercent);

    m_btnFitPart = new QPushButton(tr("Fit Part"), bottomDock);
    m_btnFitPart->setToolTip(tr("Zoom tightly onto the active layer's scan vectors (Double-Click or F)"));
    zoomRow->addWidget(m_btnFitPart);

    m_btnFitPlate = new QPushButton(tr("Fit Plate (100%)"), bottomDock);
    m_btnFitPlate->setToolTip(tr("Reset view to full build plate (R)"));
    zoomRow->addWidget(m_btnFitPlate);

    zoomRow->addStretch(1);

    m_lblCursorCoords = new QLabel(QStringLiteral("Cursor: X —  Y — mm"), bottomDock);
    m_lblCursorCoords->setObjectName(QStringLiteral("coordReadout"));
    zoomRow->addWidget(m_lblCursorCoords);

    bottomVBox->addLayout(zoomRow);
    rootLayout->addWidget(bottomDock);

    // =========================================================================
    // 5. SIGNAL / SLOT CONNECTIONS
    // =========================================================================
    connect(m_btnBrowseFolder, &QPushButton::clicked, this, [this]() {
        const QString startDir = !m_activeFolderPath.isEmpty()
                                     ? m_activeFolderPath
                                     : (!m_outputSearchRoot.isEmpty() ? m_outputSearchRoot : QDir::homePath());
        const QString chosen = QFileDialog::getExistingDirectory(
            this, tr("Select Sliced SVG Layers Directory"), startDir);
        if (!chosen.isEmpty()) {
            loadLayersFolder(chosen, false);
        }
    });

    connect(m_btnRefreshFolder, &QPushButton::clicked, this, [this]() {
        const QString typed = m_folderCombo->currentText().trimmed();
        if (!typed.isEmpty() && QDir(typed).exists()) {
            loadLayersFolder(typed, typed == m_activeFolderPath);
        } else if (!m_activeFolderPath.isEmpty()) {
            loadLayersFolder(m_activeFolderPath, true);
        }
    });

    connect(m_folderCombo, QOverload<int>::of(&QComboBox::activated), this, [this](int idx) {
        if (idx < 0) return;
        const QString dataPath = m_folderCombo->itemData(idx).toString();
        const QString target = !dataPath.isEmpty() ? dataPath : m_folderCombo->itemText(idx).trimmed();
        if (!target.isEmpty() && QDir(target).exists()) {
            loadLayersFolder(target, false);
        }
    });

    connect(m_btnOpenExplorer, &QPushButton::clicked, this, [this]() {
        const QString target = !m_activeFolderPath.isEmpty() ? m_activeFolderPath : m_outputSearchRoot;
        if (!target.isEmpty() && QDir(target).exists()) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(target));
        }
    });

    connect(m_viewModeGroup, &QButtonGroup::idClicked, this, [this](int id) {
        setViewMode(static_cast<ViewMode>(id));
    });

    connect(m_btnBuild3D, &QPushButton::clicked, this, [this]() {
        if (m_wireframeThread && m_wireframeThread->isRunning()) {
            cancelWireframeWorkerAndWait();
            return;
        }
        startWireframeBuild(false);
    });

    connect(m_btnRebuild3D, &QPushButton::clicked, this, [this]() {
        startWireframeBuild(false);
    });

    connect(m_btnAnimate3D, &QPushButton::clicked, this, &LayerPreviewWindow::toggleAnimate3D);
    connect(m_btnStopAnim, &QPushButton::clicked, this, &LayerPreviewWindow::stopAndResetAnimation);
    connect(m_btnPlay2D, &QPushButton::clicked, this, &LayerPreviewWindow::togglePlay2D);

    connect(m_cmbAnimSpeed, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        if (m_animTimer->isActive()) {
            const int lps = std::max(1, m_cmbAnimSpeed->currentData().toInt());
            m_animTimer->setInterval(std::max(16, 1000 / lps));
        }
    });

    connect(m_chkDarkTheme, &QCheckBox::toggled, this, [this](bool dark) {
        if (m_canvas2D) m_canvas2D->setDarkTheme(dark);
        if (m_viewport3D) m_viewport3D->setDarkBackground(dark);
        updateLegendSwatches();
    });

    connect(m_chkCosmeticStrokes, &QCheckBox::toggled, this, [this](bool cosmetic) {
        if (m_canvas2D) m_canvas2D->setCosmeticStrokes(cosmetic);
    });

    connect(m_chkOnionSkin, &QCheckBox::toggled, this, [this](bool enabled) {
        if (m_canvas2D) m_canvas2D->setOnionSkinEnabled(enabled);
        setCurrentLayerIndex(m_currentLayerIndex);
    });

    connect(m_btnToggleInspector, &QPushButton::toggled, this, [this](bool visible) {
        if (m_inspectorPanel) m_inspectorPanel->setVisible(visible);
    });

    connect(m_cmbColorMode3D, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (!m_viewport3D) return;
        m_viewport3D->setColorMode(idx == 0
                                       ? Infrastructure::LayerWireframeViewport::ColorMode::ZHeightGradient
                                       : Infrastructure::LayerWireframeViewport::ColorMode::UniformCyan);
    });

    connect(m_chkBuildPlane3D, &QCheckBox::toggled, this, [this](bool show) {
        if (m_viewport3D) m_viewport3D->setShowBuildPlane(show);
    });

    connect(m_chkTurntable3D, &QCheckBox::toggled, this, [this](bool orbit) {
        m_turntableOrbitEnabled = orbit;
    });

    connect(m_viewport3D, &Infrastructure::LayerWireframeViewport::userCameraInteraction, this, [this]() {
        if (m_turntableOrbitEnabled) {
            m_turntableOrbitEnabled = false;
            if (m_chkTurntable3D) {
                m_chkTurntable3D->blockSignals(true);
                m_chkTurntable3D->setChecked(false);
                m_chkTurntable3D->blockSignals(false);
            }
        }
    });

    connect(m_spinZStep, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double val) {
        if (val <= 0.0) return;
        m_layerThicknessMm = val;
        if (m_viewport3D && m_viewport3D->hasWireframe()) {
            m_viewport3D->rescaleLayerZStep(val);
        }
        setCurrentLayerIndex(m_currentLayerIndex);
    });

    auto markOptionsDirty = [this](bool) {
        m_wireframeDirty = true;
        if (m_viewport3D && m_viewport3D->hasWireframe()) {
            m_lblWireframeSummary->setText(tr("Options changed — click 'Rebuild 3D Wireframe' to update."));
        }
    };
    connect(m_chkIncludeSupports3D, &QCheckBox::toggled, this, markOptionsDirty);
    connect(m_chkIncludeHoles3D, &QCheckBox::toggled, this, markOptionsDirty);

    // Layer navigation controls
    connect(m_layerSlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_updatingLayerControls) return;
        if (m_isAnimating3D || m_isPlaying2D) {
            m_animTimer->stop();
            m_isAnimating3D = false;
            m_isPlaying2D = false;
            m_btnAnimate3D->setText(tr("Animate 3D"));
            m_btnPlay2D->setText(tr("Play 2D"));
        }
        setCurrentLayerIndex(val);
    });

    connect(m_layerSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int oneBased) {
        if (m_updatingLayerControls) return;
        setCurrentLayerIndex(oneBased - 1);
    });

    connect(m_btnFirstLayer, &QPushButton::clicked, this, [this]() { setCurrentLayerIndex(0); });
    connect(m_btnLastLayer, &QPushButton::clicked, this, [this]() {
        if (!m_layerFiles.empty()) setCurrentLayerIndex(static_cast<int>(m_layerFiles.size()) - 1);
    });
    connect(m_btnPrevLayer, &QPushButton::clicked, this, [this]() {
        setCurrentLayerIndex(m_currentLayerIndex - 1);
    });
    connect(m_btnNextLayer, &QPushButton::clicked, this, [this]() {
        setCurrentLayerIndex(m_currentLayerIndex + 1);
    });

    // Two-way logarithmic Zoom Slider <-> SvgVectorCanvasWidget sync
    connect(m_zoomSlider, &QSlider::valueChanged, this, [this](int sliderVal) {
        if (m_updatingZoomControls || !m_canvas2D) return;
        m_canvas2D->setZoomFactor(SvgVectorCanvasWidget::sliderValueToZoom(sliderVal));
    });

    connect(m_canvas2D, &SvgVectorCanvasWidget::zoomFactorChanged, this, [this](double factor) {
        m_updatingZoomControls = true;
        m_zoomSlider->setValue(SvgVectorCanvasWidget::zoomToSliderValue(factor));
        const double pct = factor * 100.0;
        if (pct >= 1000.0) {
            m_lblZoomPercent->setText(QStringLiteral("%1%").arg(std::lround(pct)));
        } else {
            m_lblZoomPercent->setText(QStringLiteral("%1%").arg(pct, 0, 'f', (pct < 100.0) ? 1 : 0));
        }
        m_updatingZoomControls = false;
    });

    connect(m_btnZoomIn, &QPushButton::clicked, m_canvas2D, &SvgVectorCanvasWidget::zoomInStep);
    connect(m_btnZoomOut, &QPushButton::clicked, m_canvas2D, &SvgVectorCanvasWidget::zoomOutStep);
    connect(m_btnFitPart, &QPushButton::clicked, m_canvas2D, &SvgVectorCanvasWidget::fitToVectors);
    connect(m_btnFitPlate, &QPushButton::clicked, m_canvas2D, &SvgVectorCanvasWidget::fitToBuildPlate);

    connect(m_canvas2D, &SvgVectorCanvasWidget::cursorWorldPositionChanged,
            this, [this](double xMm, double yMm, bool inside) {
        if (!inside) {
            m_lblCursorCoords->setText(tr("Cursor: X —  Y — mm"));
        } else {
            m_lblCursorCoords->setText(
                QStringLiteral("Cursor: X %1%2 mm   Y %3%4 mm")
                    .arg(xMm >= 0.0 ? QStringLiteral("+") : QString())
                    .arg(xMm, 0, 'f', 3)
                    .arg(yMm >= 0.0 ? QStringLiteral("+") : QString())
                    .arg(yMm, 0, 'f', 3));
        }
    });
}

void LayerPreviewWindow::applyWindowStylesheet() {
    setStyleSheet(QStringLiteral(R"(
        QWidget {
            background-color: #1A1F29;
            color: #E2E8F0;
            font-family: "Segoe UI", sans-serif;
            font-size: 12px;
        }
        QFrame#folderBar {
            background-color: #11151C;
            border-bottom: 1px solid #2A3241;
        }
        QFrame#actionBar {
            background-color: #161B24;
            border-bottom: 1px solid #2A3241;
        }
        QFrame#camBar3D {
            background-color: #131820;
            border-bottom: 1px solid #262E3D;
        }
        QFrame#bottomDock {
            background-color: #12161E;
            border-top: 1px solid #2A3241;
        }
        QFrame#vSep {
            color: #2E3748;
        }
        QLabel#barSectionLabel {
            font-weight: bold;
            color: #93C5FD;
        }
        QLabel#pillBadge {
            background-color: #242C3A;
            border: 1px solid #364156;
            border-radius: 4px;
            padding: 2px 6px;
            font-weight: bold;
            color: #7DD3FC;
        }
        QLabel#fileBadge {
            color: #CBD5E1;
            font-family: Consolas, monospace;
        }
        QLabel#coordReadout {
            color: #94A3B8;
            font-family: Consolas, monospace;
            font-size: 11px;
        }
        QLabel#countBadge {
            color: #94A3B8;
            font-family: Consolas, monospace;
            font-size: 11px;
        }
        QLabel#statKey {
            color: #94A3B8;
        }
        QLabel#statVal {
            color: #F1F5F9;
            font-weight: 600;
        }
        QGroupBox {
            border: 1px solid #2B3445;
            border-radius: 6px;
            margin-top: 8px;
            padding-top: 6px;
            font-weight: bold;
            color: #93C5FD;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            left: 8px;
            padding: 0 4px;
        }
        QPushButton {
            background-color: #262F3F;
            border: 1px solid #384459;
            border-radius: 4px;
            padding: 4px 10px;
            color: #E2E8F0;
        }
        QPushButton:hover {
            background-color: #323E54;
            border-color: #4F607D;
        }
        QPushButton:pressed, QPushButton:checked {
            background-color: #1D4ED8;
            border-color: #3B82F6;
            color: #FFFFFF;
        }
        QPushButton:disabled {
            background-color: #1B202B;
            color: #556277;
            border-color: #262E3D;
        }
        QPushButton#primaryBtn {
            background-color: #0284C7;
            border-color: #38BDF8;
            font-weight: bold;
            color: #FFFFFF;
        }
        QPushButton#primaryBtn:hover {
            background-color: #0369A1;
        }
        QPushButton#accentBtn {
            background-color: #0D9488;
            border-color: #2DD4BF;
            font-weight: bold;
            color: #FFFFFF;
        }
        QPushButton#accentBtn:hover {
            background-color: #0F766E;
        }
        QPushButton#camBtn, QPushButton#miniBtn {
            padding: 2px 7px;
            font-size: 11px;
        }
        QComboBox, QSpinBox, QDoubleSpinBox {
            background-color: #0F131A;
            border: 1px solid #364156;
            border-radius: 4px;
            padding: 3px 6px;
            color: #F1F5F9;
        }
        QComboBox QAbstractItemView {
            background-color: #161C26;
            color: #F1F5F9;
            selection-background-color: #1D4ED8;
            selection-color: #FFFFFF;
            border: 1px solid #384459;
        }
        QScrollArea#inspectorScroll {
            border: none;
            border-left: 1px solid #2A3241;
            background-color: #161B24;
        }
        QSlider::groove:horizontal {
            height: 6px;
            background: #273042;
            border-radius: 3px;
        }
        QSlider::sub-page:horizontal {
            background: #38BDF8;
            border-radius: 3px;
        }
        QSlider::handle:horizontal {
            background: #F8FAFC;
            border: 1px solid #0284C7;
            width: 14px;
            margin: -5px 0;
            border-radius: 7px;
        }
        QProgressBar {
            background-color: #11151C;
            border: 1px solid #364156;
            border-radius: 4px;
            text-align: center;
            color: #E2E8F0;
        }
        QProgressBar::chunk {
            background-color: #0284C7;
            border-radius: 3px;
        }
    )"));
}

void LayerPreviewWindow::updateLegendSwatches() {
    const bool dark = m_chkDarkTheme ? m_chkDarkTheme->isChecked() : true;
    for (std::size_t g = 0; g < Svg::kScanVectorGroupCount; ++g) {
        if (!m_groupSwatches[g]) continue;
        const QColor col = SvgVectorCanvasWidget::colorForGroup(static_cast<Svg::ScanVectorGroup>(g), dark);
        m_groupSwatches[g]->setStyleSheet(
            QStringLiteral("background-color: %1; border: 1px solid #64748B; border-radius: 2px;")
                .arg(col.name()));
    }
}

void LayerPreviewWindow::syncWithSlicerContext(const QString& outputSearchRoot,
                                               double layerThicknessMm,
                                               double plateRadiusMm,
                                               bool autoSwitchToNewest) {
    if (!outputSearchRoot.isEmpty()) {
        m_outputSearchRoot = QDir::fromNativeSeparators(outputSearchRoot);
    }
    if (layerThicknessMm > 0.0) {
        m_layerThicknessMm = layerThicknessMm;
        if (m_spinZStep) {
            m_spinZStep->blockSignals(true);
            m_spinZStep->setValue(layerThicknessMm);
            m_spinZStep->blockSignals(false);
        }
    }
    if (plateRadiusMm > 10.0) {
        m_plateRadiusMm = plateRadiusMm;
        if (m_canvas2D) m_canvas2D->setDefaultPlateRadiusMm(plateRadiusMm);
        if (m_viewport3D) m_viewport3D->setBuildPlateRadius(plateRadiusMm);
    }

    QString newestFolder;
    populateDiscoveredFolders(m_outputSearchRoot, newestFolder);

    if (autoSwitchToNewest && !newestFolder.isEmpty()) {
        if (m_activeFolderPath.isEmpty() || newestFolder != m_activeFolderPath) {
            loadLayersFolder(newestFolder, false);
            return;
        }
        loadLayersFolder(m_activeFolderPath, true);
        return;
    }

    if (m_activeFolderPath.isEmpty()) {
        QSettings settings(QStringLiteral("ShahidMustafa"), QStringLiteral("MarcSLM"));
        const QString lastUsed = settings.value(QStringLiteral("layerPreview/lastFolder")).toString();
        if (!lastUsed.isEmpty() && countSvgFilesFast(lastUsed) > 0) {
            loadLayersFolder(lastUsed, false);
        }
    }
}

void LayerPreviewWindow::populateDiscoveredFolders(const QString& searchRoot, QString& outNewestFolder) {
    outNewestFolder.clear();

    struct FolderCandidate {
        QString path;
        QDateTime lastModified;
        int svgCount = 0;
    };
    std::vector<FolderCandidate> candidates;

    auto scanParentDir = [&](const QString& parentPath) {
        if (parentPath.isEmpty()) return;
        QDir parentDir(parentPath);
        if (!parentDir.exists()) return;

        const int directSvgs = countSvgFilesFast(parentDir.absolutePath());
        if (directSvgs > 0) {
            candidates.push_back(FolderCandidate{
                QDir::cleanPath(parentDir.absolutePath()),
                QFileInfo(parentDir.absolutePath()).lastModified(),
                directSvgs
            });
        }

        const QFileInfoList subDirs = parentDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo& sub : subDirs) {
            const int cnt = countSvgFilesFast(sub.absoluteFilePath());
            if (cnt > 0) {
                candidates.push_back(FolderCandidate{
                    QDir::cleanPath(sub.absoluteFilePath()),
                    sub.lastModified(),
                    cnt
                });
            }
        }
    };

    scanParentDir(searchRoot);
    const QString appDir = QCoreApplication::applicationDirPath();
    if (QDir::cleanPath(searchRoot) != QDir::cleanPath(appDir + QStringLiteral("/OutPut"))) {
        scanParentDir(appDir + QStringLiteral("/OutPut"));
    }
    scanParentDir(appDir + QStringLiteral("/output"));

    std::sort(candidates.begin(), candidates.end(), [](const FolderCandidate& a, const FolderCandidate& b) {
        return a.lastModified > b.lastModified;
    });

    if (!candidates.empty()) {
        outNewestFolder = candidates.front().path;
    }

    QSettings settings(QStringLiteral("ShahidMustafa"), QStringLiteral("MarcSLM"));
    const QStringList recents = settings.value(QStringLiteral("layerPreview/recentFolders")).toStringList();

    m_folderCombo->blockSignals(true);
    m_folderCombo->clear();

    QStringList addedPaths;
    for (const auto& c : candidates) {
        if (addedPaths.contains(c.path, Qt::CaseInsensitive)) continue;
        addedPaths.push_back(c.path);
        const QString display = QStringLiteral("%1  (%2 layers)").arg(QDir::toNativeSeparators(c.path)).arg(c.svgCount);
        m_folderCombo->addItem(display, c.path);
    }
    for (const QString& rec : recents) {
        const QString clean = QDir::cleanPath(rec);
        if (clean.isEmpty() || addedPaths.contains(clean, Qt::CaseInsensitive)) continue;
        const int cnt = countSvgFilesFast(clean);
        if (cnt <= 0) continue;
        addedPaths.push_back(clean);
        m_folderCombo->addItem(QStringLiteral("%1  (%2 layers)").arg(QDir::toNativeSeparators(clean)).arg(cnt), clean);
    }

    if (!m_activeFolderPath.isEmpty()) {
        const int idx = m_folderCombo->findData(QDir::cleanPath(m_activeFolderPath));
        if (idx >= 0) {
            m_folderCombo->setCurrentIndex(idx);
        } else {
            m_folderCombo->setEditText(QDir::toNativeSeparators(m_activeFolderPath));
        }
    }
    m_folderCombo->blockSignals(false);
}

void LayerPreviewWindow::saveRecentFolderToSettings(const QString& folderPath) {
    QSettings settings(QStringLiteral("ShahidMustafa"), QStringLiteral("MarcSLM"));
    const QString clean = QDir::cleanPath(folderPath);
    settings.setValue(QStringLiteral("layerPreview/lastFolder"), clean);

    QStringList recents = settings.value(QStringLiteral("layerPreview/recentFolders")).toStringList();
    recents.removeAll(clean);
    recents.prepend(clean);
    while (recents.size() > 10) {
        recents.removeLast();
    }
    settings.setValue(QStringLiteral("layerPreview/recentFolders"), recents);
}

bool LayerPreviewWindow::loadLayersFolder(const QString& folderPath, bool preserveViewIfSameFolder) {
    stopAndResetAnimation();
    cancelWireframeWorkerAndWait();
    clearLayerCache();

    const QString cleanDir = QDir::cleanPath(folderPath);
    QDir dir(cleanDir);
    if (!dir.exists()) {
        m_canvas2D->setEmptyStateMessage(tr("Layers Folder Not Found"),
                                         QDir::toNativeSeparators(folderPath));
        return false;
    }

    const QFileInfoList rawFiles = dir.entryInfoList(QStringList{QStringLiteral("*.svg")},
                                                     QDir::Files | QDir::Readable);
    std::vector<LayerFileEntry> discovered;
    discovered.reserve(static_cast<std::size_t>(rawFiles.size()));

    for (const QFileInfo& info : rawFiles) {
        if (info.size() <= 0) continue; // Ignore zero-byte / partially created files
        const QString fname = info.fileName();
        if (fname.endsWith(QStringLiteral(".tmp.svg"), Qt::CaseInsensitive) ||
            fname.endsWith(QStringLiteral(".part.svg"), Qt::CaseInsensitive)) {
            continue;
        }
        LayerFileEntry entry;
        entry.fileName = fname;
        entry.fullPath = info.absoluteFilePath();
        entry.extractedLayerNumber = Svg::extractLayerNumberFromStem(info.completeBaseName().toStdString(), -1);
        discovered.push_back(std::move(entry));
    }

    // Natural numeric sorting (Layer0, Layer1, Layer2, ..., Layer10, ..., Layer100)
    std::sort(discovered.begin(), discovered.end(), [](const LayerFileEntry& a, const LayerFileEntry& b) {
        return Svg::naturalLess(a.fileName.toStdString(), b.fileName.toStdString());
    });

    for (std::size_t i = 0; i < discovered.size(); ++i) {
        if (discovered[i].extractedLayerNumber < 0) {
            discovered[i].extractedLayerNumber = static_cast<int>(i);
        }
    }

    const bool sameFolder = (QString::compare(cleanDir, m_activeFolderPath, Qt::CaseInsensitive) == 0);
    const int previousIdx = m_currentLayerIndex;

    m_activeFolderPath = cleanDir;
    m_layerFiles = std::move(discovered);
    m_wireframeDirty = true;
    if (m_viewport3D) {
        m_viewport3D->clearWireframe();
    }
    m_lblWireframeSummary->setText(tr("3D Wireframe: Click '2D to 3D' to reconstruct"));

    saveRecentFolderToSettings(cleanDir);
    QString unusedNewest;
    populateDiscoveredFolders(m_outputSearchRoot, unusedNewest);
    m_folderCombo->setEditText(QDir::toNativeSeparators(cleanDir));

    if (m_layerFiles.empty()) {
        m_updatingLayerControls = true;
        m_layerSlider->setRange(0, 0);
        m_layerSlider->setEnabled(false);
        m_layerSpin->setRange(0, 0);
        m_layerSpin->setEnabled(false);
        m_lblLayerTotal->setText(QStringLiteral("/ 0"));
        m_lblZReadout->setText(QStringLiteral("Z: 0.000 mm"));
        m_lblFileNameBadge->setText(QStringLiteral("—"));
        m_updatingLayerControls = false;

        m_canvas2D->clearCanvas();
        m_canvas2D->setEmptyStateMessage(tr("No .svg Files Found in Selected Folder"),
                                         QDir::toNativeSeparators(cleanDir));
        updateLayerTelemetryUi(-1, nullptr);
        return false;
    }

    const int count = static_cast<int>(m_layerFiles.size());
    m_updatingLayerControls = true;
    m_layerSlider->setRange(0, count - 1);
    m_layerSlider->setEnabled(true);
    m_layerSpin->setRange(1, count);
    m_layerSpin->setEnabled(true);
    m_lblLayerTotal->setText(QStringLiteral("/ %1").arg(count));
    m_updatingLayerControls = false;

    const int targetIdx = (preserveViewIfSameFolder && sameFolder)
                              ? std::clamp(previousIdx, 0, count - 1)
                              : 0;
    setCurrentLayerIndex(targetIdx);

    if (!(preserveViewIfSameFolder && sameFolder)) {
        // Fit onto part scan vectors if non-empty, otherwise fit build plate
        const auto firstData = getOrLoadLayerData(targetIdx);
        if (firstData && firstData->vectorBoundsMm.isValid()) {
            m_canvas2D->fitToVectors();
        } else {
            m_canvas2D->fitToBuildPlate();
        }
    }
    return true;
}

void LayerPreviewWindow::clearLayerCache() {
    m_layerCache.clear();
    m_lruList.clear();
}

std::shared_ptr<const Svg::SvgLayerData> LayerPreviewWindow::getOrLoadLayerData(int index) {
    if (index < 0 || index >= static_cast<int>(m_layerFiles.size())) {
        return nullptr;
    }

    const auto it = m_layerCache.find(index);
    if (it != m_layerCache.end()) {
        m_lruList.erase(it->second.lruIt);
        m_lruList.push_front(index);
        it->second.lruIt = m_lruList.begin();
        return it->second.data;
    }

    auto parsed = std::make_shared<Svg::SvgLayerData>();
    std::string err;
    const QByteArray utf8Path = m_layerFiles[static_cast<std::size_t>(index)].fullPath.toUtf8();
    if (!Svg::SvgLayerParser::parseFile(utf8Path.toStdString(), *parsed, &err)) {
        return nullptr;
    }

    if (m_layerCache.size() >= kMaxCachedLayers && !m_lruList.empty()) {
        const int evictKey = m_lruList.back();
        m_lruList.pop_back();
        m_layerCache.erase(evictKey);
    }

    m_lruList.push_front(index);
    m_layerCache.emplace(index, CacheNode{parsed, m_lruList.begin()});
    return parsed;
}

double LayerPreviewWindow::layerZHeightMm(int index, const Svg::SvgLayerData* loadedData) const noexcept {
    if (loadedData && loadedData->plate.hasExplicitZ) {
        return loadedData->plate.explicitZMm;
    }
    if (index >= 0 && index < static_cast<int>(m_layerFiles.size())) {
        const int layerNum = m_layerFiles[static_cast<std::size_t>(index)].extractedLayerNumber;
        return static_cast<double>(layerNum) * m_layerThicknessMm;
    }
    return 0.0;
}

void LayerPreviewWindow::setCurrentLayerIndex(int index, bool fromAnimation) {
    if (m_layerFiles.empty()) return;
    const int clamped = std::clamp(index, 0, static_cast<int>(m_layerFiles.size()) - 1);
    m_currentLayerIndex = clamped;

    m_updatingLayerControls = true;
    m_layerSlider->setValue(clamped);
    m_layerSpin->setValue(clamped + 1);
    m_updatingLayerControls = false;

    std::shared_ptr<const Svg::SvgLayerData> currentData;
    std::shared_ptr<const Svg::SvgLayerData> prevData;

    // Load 2D SVG vectors whenever 2D canvas is visible (in 2D or Split View)
    if (m_viewMode != ViewMode::View3D) {
        currentData = getOrLoadLayerData(clamped);
        if (m_chkOnionSkin && m_chkOnionSkin->isChecked() && clamped > 0) {
            prevData = getOrLoadLayerData(clamped - 1);
        }
        m_canvas2D->setLayerData(currentData, prevData);
    }

    const double zMm = layerZHeightMm(clamped, currentData.get());
    m_lblZReadout->setText(QStringLiteral("Z: %1 mm").arg(zMm, 0, 'f', 3));
    m_lblFileNameBadge->setText(m_layerFiles[static_cast<std::size_t>(clamped)].fileName);

    updateLayerTelemetryUi(clamped, currentData.get());

    if (m_viewport3D && m_viewport3D->hasWireframe()) {
        if (fromAnimation && m_isAnimating3D) {
            m_viewport3D->setLayerVisibilityState(clamped, clamped);
        } else {
            // When scrubbing manually while paused, show full stack (or progressive up to layer if paused mid-anim)
            // with bright amber active-layer ring moving smoothly up and down the 3D wireframe!
            m_viewport3D->setLayerVisibilityState(-1, clamped);
        }
    }
}

void LayerPreviewWindow::updateLayerTelemetryUi(int index, const Svg::SvgLayerData* layerData) {
    if (index < 0 || index >= static_cast<int>(m_layerFiles.size())) {
        m_lblStatFile->setText(QStringLiteral("—"));
        m_lblStatZ->setText(QStringLiteral("—"));
        m_lblStatSegments->setText(QStringLiteral("0"));
        m_lblStatBounds->setText(QStringLiteral("—"));
        for (QLabel* cnt : m_groupCounts) {
            if (cnt) cnt->setText(QStringLiteral("0"));
        }
        return;
    }

    m_lblStatFile->setText(m_layerFiles[static_cast<std::size_t>(index)].fileName);
    m_lblStatZ->setText(QStringLiteral("%1 mm").arg(layerZHeightMm(index, layerData), 0, 'f', 3));

    if (!layerData) {
        m_lblStatSegments->setText(QStringLiteral("—"));
        m_lblStatBounds->setText(QStringLiteral("—"));
        return;
    }

    m_lblStatSegments->setText(QString::number(static_cast<qulonglong>(layerData->totalSegmentCount)));
    if (layerData->vectorBoundsMm.isValid()) {
        m_lblStatBounds->setText(
            QStringLiteral("%1 × %2 mm")
                .arg(layerData->vectorBoundsMm.width(), 0, 'f', 2)
                .arg(layerData->vectorBoundsMm.height(), 0, 'f', 2));
    } else {
        m_lblStatBounds->setText(tr("Empty Layer"));
    }

    for (std::size_t g = 0; g < Svg::kScanVectorGroupCount; ++g) {
        if (m_groupCounts[g]) {
            m_groupCounts[g]->setText(QString::number(static_cast<qulonglong>(layerData->groupVectorCounts[g])));
        }
    }
}

void LayerPreviewWindow::setViewMode(ViewMode mode) {
    m_viewMode = mode;
    if (m_viewModeGroup) {
        if (QAbstractButton* btn = m_viewModeGroup->button(static_cast<int>(mode))) {
            btn->setChecked(true);
        }
    }

    switch (mode) {
        case ViewMode::View2D:
            m_canvas2D->setVisible(true);
            m_pane3D->setVisible(false);
            setCurrentLayerIndex(m_currentLayerIndex);
            break;
        case ViewMode::SplitView:
            m_canvas2D->setVisible(true);
            m_pane3D->setVisible(true);
            m_mainSplitter->setSizes({width() / 2, width() / 2});
            setCurrentLayerIndex(m_currentLayerIndex);
            break;
        case ViewMode::View3D:
            m_canvas2D->setVisible(false);
            m_pane3D->setVisible(true);
            break;
    }
}

void LayerPreviewWindow::cancelWireframeWorkerAndWait() {
    if (m_wireframeCancelFlag) {
        m_wireframeCancelFlag->store(true, std::memory_order_relaxed);
    }
    if (QThread* thread = m_wireframeThread.data()) {
        QObject::disconnect(thread, nullptr, this, nullptr);
        m_wireframeThread.clear();
        if (thread->isRunning()) {
            thread->requestInterruption();
            thread->wait();
        }
        delete thread;
    }
    if (m_buildProgressBar) {
        m_buildProgressBar->setVisible(false);
    }
    if (m_btnBuild3D) {
        m_btnBuild3D->setText(tr("2D to 3D"));
    }
    if (m_btnRebuild3D) {
        m_btnRebuild3D->setEnabled(true);
    }
}

void LayerPreviewWindow::startWireframeBuild(bool autoStart3DAnimation) {
    if (m_layerFiles.empty()) {
        QMessageBox::information(this, tr("No SVG Layers"),
                                 tr("Please select a Layers folder containing sliced .svg files first."));
        return;
    }

    stopAndResetAnimation();
    cancelWireframeWorkerAndWait();

    // Auto-switch from 2D View to Split View so user sees both 2D scan vectors and 3D wireframe
    if (m_viewMode == ViewMode::View2D) {
        setViewMode(ViewMode::SplitView);
    }

    const std::vector<LayerFileEntry> filesSnapshot = m_layerFiles;
    const double zStepSnapshot = m_layerThicknessMm;
    Svg::PerimeterExtractionOptions extractOpts;
    extractOpts.includeSupportContours = m_chkIncludeSupports3D && m_chkIncludeSupports3D->isChecked();
    extractOpts.includeInternalHoles = m_chkIncludeHoles3D && m_chkIncludeHoles3D->isChecked();

    auto cancelFlag = std::make_shared<std::atomic<bool>>(false);
    m_wireframeCancelFlag = cancelFlag;

    m_btnBuild3D->setText(tr("Cancel 3D Build"));
    m_btnRebuild3D->setEnabled(false);
    m_buildProgressBar->setRange(0, static_cast<int>(filesSnapshot.size()));
    m_buildProgressBar->setValue(0);
    m_buildProgressBar->setFormat(tr("Building 3D: %v / %m"));
    m_buildProgressBar->setVisible(true);
    m_lblWireframeSummary->setText(tr("Extracting outer perimeters..."));

    QPointer<LayerPreviewWindow> self(this);

    QThread* worker = QThread::create([self, filesSnapshot, zStepSnapshot, extractOpts, cancelFlag, autoStart3DAnimation]() {
        std::vector<Svg::WireframeLayer3D> builtLayers;
        builtLayers.reserve(filesSnapshot.size());
        double detectedPlateRadiusMm = 80.0;

        const int total = static_cast<int>(filesSnapshot.size());
        for (int i = 0; i < total; ++i) {
            if (cancelFlag->load(std::memory_order_relaxed) ||
                QThread::currentThread()->isInterruptionRequested()) {
                return;
            }

            const LayerFileEntry& entry = filesSnapshot[static_cast<std::size_t>(i)];
            Svg::SvgLayerData parsed;
            if (Svg::SvgLayerParser::parseFile(entry.fullPath.toUtf8().toStdString(), parsed)) {
                if (parsed.plate.hasExplicitPlateCircle && parsed.plate.plateRadiusMm > 10.0) {
                    detectedPlateRadiusMm = parsed.plate.plateRadiusMm;
                }
                Svg::WireframeLayer3D wfLayer;
                wfLayer.layerIndex = entry.extractedLayerNumber;
                wfLayer.zHeightMm = parsed.plate.hasExplicitZ
                                        ? parsed.plate.explicitZMm
                                        : (static_cast<double>(entry.extractedLayerNumber) * zStepSnapshot);
                wfLayer.loops = Svg::OuterPerimeterExtractor::extractLayerLoops(parsed, extractOpts);
                builtLayers.push_back(std::move(wfLayer));
            } else {
                Svg::WireframeLayer3D emptyLayer;
                emptyLayer.layerIndex = entry.extractedLayerNumber;
                emptyLayer.zHeightMm = static_cast<double>(entry.extractedLayerNumber) * zStepSnapshot;
                builtLayers.push_back(std::move(emptyLayer));
            }

            if ((i % 8 == 0 || i + 1 == total) && self && !cancelFlag->load(std::memory_order_relaxed)) {
                const int done = i + 1;
                QMetaObject::invokeMethod(self.data(), [self, done]() {
                    if (self && self->m_buildProgressBar) {
                        self->m_buildProgressBar->setValue(done);
                    }
                }, Qt::QueuedConnection);
            }
        }

        if (!self || cancelFlag->load(std::memory_order_relaxed)) {
            return;
        }

        QMetaObject::invokeMethod(self.data(),
                                  [self,
                                   cancelFlag,
                                   layers = std::move(builtLayers),
                                   detectedPlateRadiusMm,
                                   autoStart3DAnimation]() {
            if (!self || cancelFlag->load(std::memory_order_relaxed)) return;

            self->m_buildProgressBar->setVisible(false);
            self->m_btnBuild3D->setText(tr("2D to 3D"));
            self->m_btnRebuild3D->setEnabled(true);
            self->m_wireframeDirty = false;

            self->m_viewport3D->setWireframeLayers(layers, detectedPlateRadiusMm, true);
            self->m_viewport3D->setLayerVisibilityState(-1, self->m_currentLayerIndex);

            self->m_lblWireframeSummary->setText(
                tr("3D Wireframe Ready: %1 layers | %2 outer loops | %3 vertices")
                    .arg(layers.size())
                    .arg(self->m_viewport3D->totalLoopCount())
                    .arg(self->m_viewport3D->totalVertexCount()));

            if (autoStart3DAnimation && self->m_viewport3D->hasWireframe()) {
                self->m_currentLayerIndex = 0;
                self->toggleAnimate3D();
            }
        }, Qt::QueuedConnection);
    });

    m_wireframeThread = worker;
    connect(worker, &QThread::finished, this, [this, worker]() {
        if (m_wireframeThread == worker) {
            m_wireframeThread.clear();
            m_buildProgressBar->setVisible(false);
            m_btnBuild3D->setText(tr("2D to 3D"));
            m_btnRebuild3D->setEnabled(true);
        }
        worker->deleteLater();
    });
    worker->start();
}

void LayerPreviewWindow::toggleAnimate3D() {
    if (m_layerFiles.empty()) return;

    // If 3D wireframe isn't built yet (or options changed), build it first and auto-start animation!
    if (!m_viewport3D->hasWireframe() || m_wireframeDirty) {
        startWireframeBuild(true);
        return;
    }

    if (m_viewMode == ViewMode::View2D) {
        setViewMode(ViewMode::SplitView);
    }

    if (m_isAnimating3D) {
        // Pause
        m_animTimer->stop();
        m_isAnimating3D = false;
        m_btnAnimate3D->setText(tr("Resume 3D"));
        return;
    }

    // Stop 2D-only playback if active
    m_isPlaying2D = false;
    m_btnPlay2D->setText(tr("Play 2D"));

    if (m_currentLayerIndex >= static_cast<int>(m_layerFiles.size()) - 1) {
        m_currentLayerIndex = 0;
    }

    m_isAnimating3D = true;
    m_btnAnimate3D->setText(tr("Pause 3D"));
    m_btnStopAnim->setEnabled(true);

    setCurrentLayerIndex(m_currentLayerIndex, true);

    const int lps = std::max(1, m_cmbAnimSpeed->currentData().toInt());
    m_animTimer->start(std::max(16, 1000 / lps));
}

void LayerPreviewWindow::stopAndResetAnimation() {
    if (m_animTimer) {
        m_animTimer->stop();
    }
    m_isAnimating3D = false;
    m_isPlaying2D = false;

    if (m_btnAnimate3D) m_btnAnimate3D->setText(tr("Animate 3D"));
    if (m_btnPlay2D) m_btnPlay2D->setText(tr("Play 2D"));
    if (m_btnStopAnim) m_btnStopAnim->setEnabled(false);

    if (m_viewport3D && m_viewport3D->hasWireframe()) {
        m_viewport3D->setLayerVisibilityState(-1, m_currentLayerIndex);
    }
}

void LayerPreviewWindow::togglePlay2D() {
    if (m_layerFiles.empty()) return;

    if (m_isPlaying2D) {
        m_animTimer->stop();
        m_isPlaying2D = false;
        m_btnPlay2D->setText(tr("Play 2D"));
        return;
    }

    m_isAnimating3D = false;
    m_btnAnimate3D->setText(tr("Animate 3D"));

    if (m_currentLayerIndex >= static_cast<int>(m_layerFiles.size()) - 1) {
        m_currentLayerIndex = 0;
    }

    m_isPlaying2D = true;
    m_btnPlay2D->setText(tr("Pause 2D"));
    m_btnStopAnim->setEnabled(true);

    const int lps = std::max(1, m_cmbAnimSpeed->currentData().toInt());
    m_animTimer->start(std::max(16, 1000 / lps));
}

void LayerPreviewWindow::onAnimationTick() {
    if (m_layerFiles.empty()) {
        stopAndResetAnimation();
        return;
    }

    int nextIdx = m_currentLayerIndex + 1;
    if (nextIdx >= static_cast<int>(m_layerFiles.size())) {
        if (m_chkAnimLoop && m_chkAnimLoop->isChecked()) {
            nextIdx = 0;
        } else {
            m_animTimer->stop();
            m_isAnimating3D = false;
            m_isPlaying2D = false;
            m_btnAnimate3D->setText(tr("Animate 3D"));
            m_btnPlay2D->setText(tr("Play 2D"));
            return;
        }
    }

    setCurrentLayerIndex(nextIdx, m_isAnimating3D);

    if (m_isAnimating3D && m_turntableOrbitEnabled && m_viewport3D) {
        m_viewport3D->orbitAzimuth(0.55);
    }
}

void LayerPreviewWindow::keyPressEvent(QKeyEvent* event) {
    switch (event->key()) {
        case Qt::Key_Up:
        case Qt::Key_Right:
            setCurrentLayerIndex(m_currentLayerIndex + 1);
            event->accept();
            return;
        case Qt::Key_Down:
        case Qt::Key_Left:
            setCurrentLayerIndex(m_currentLayerIndex - 1);
            event->accept();
            return;
        case Qt::Key_PageUp:
            setCurrentLayerIndex(m_currentLayerIndex + 10);
            event->accept();
            return;
        case Qt::Key_PageDown:
            setCurrentLayerIndex(m_currentLayerIndex - 10);
            event->accept();
            return;
        case Qt::Key_Home:
            setCurrentLayerIndex(0);
            event->accept();
            return;
        case Qt::Key_End:
            if (!m_layerFiles.empty()) {
                setCurrentLayerIndex(static_cast<int>(m_layerFiles.size()) - 1);
            }
            event->accept();
            return;
        case Qt::Key_Space:
            if (m_viewMode == ViewMode::View2D && (!m_viewport3D || !m_viewport3D->hasWireframe())) {
                togglePlay2D();
            } else {
                toggleAnimate3D();
            }
            event->accept();
            return;
        case Qt::Key_F:
            if (m_canvas2D && m_canvas2D->isVisible()) m_canvas2D->fitToVectors();
            if (m_viewport3D && m_viewport3D->isVisible()) m_viewport3D->fitAll();
            event->accept();
            return;
        case Qt::Key_R:
            if (m_canvas2D && m_canvas2D->isVisible()) m_canvas2D->fitToBuildPlate();
            event->accept();
            return;
        case Qt::Key_Plus:
        case Qt::Key_Equal:
            if (m_canvas2D) m_canvas2D->zoomInStep();
            event->accept();
            return;
        case Qt::Key_Minus:
            if (m_canvas2D) m_canvas2D->zoomOutStep();
            event->accept();
            return;
        case Qt::Key_F5:
            if (!m_activeFolderPath.isEmpty()) {
                loadLayersFolder(m_activeFolderPath, true);
            }
            event->accept();
            return;
        default:
            break;
    }
    QWidget::keyPressEvent(event);
}

} // namespace Presentation
} // namespace MarcSLM
