#include "mainwindow.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QMetaObject>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QThread>
#include <QUndoStack>
#include <QVBoxLayout>
#include <QSettings>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QUrl>

#include "../core/scene/TransformMath.hpp"

// ============================================================================
// Constructor and Destructor
// ============================================================================

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_scene(new MarcSLM::Scene::BuildPlateScene(100.0, 200.0, this))
    , m_undoStack(new QUndoStack(this))
    , m_apiService(std::make_unique<MarcSLM::Infrastructure::MarcApiService>())
    , m_supportController(new MarcSLM::Infrastructure::SupportPreviewController(m_scene, m_apiService.get(), this))
{
    QWidget *central = new QWidget(this);
    this->setCentralWidget(central);

    this->setupUserInterface(central);
    this->updateSidebarStatistics();
    restoreWorkspaceState();
}

MainWindow::~MainWindow()
{
    if (m_supportController) {
        m_supportController->cancelAndWait();
    }
    if (QThread *thread = m_sliceThread.data()) {
        QObject::disconnect(thread, nullptr, this, nullptr);
        m_sliceThread.clear();
        if (m_apiService) {
            m_apiService->cancelActiveOperation();
        }
        if (thread->isRunning()) {
            thread->requestInterruption();
            thread->wait();
        }
        delete thread;
    }
    m_sliceStagingDir.reset();
    saveWorkspaceState();
}

// ============================================================================
// UI Setup Methods
// ============================================================================

void MainWindow::setupUserInterface(QWidget *centralWidget)
{
    if (!centralWidget) {
        centralWidget = new QWidget(this);
        setCentralWidget(centralWidget);
    }

    QVBoxLayout *mainLayout = new QVBoxLayout(centralWidget);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    m_ribbon = new MarcSLM::Presentation::IndustrialRibbonBar(this);
    mainLayout->addWidget(m_ribbon, 0);

    m_viewport = new MarcSLM::Infrastructure::BuildPlateViewport(m_scene, m_undoStack, centralWidget);
    m_viewport->setObjectName(QStringLiteral("buildPlateViewport"));
    mainLayout->addWidget(m_viewport, 1);

    m_modelsDock = new QDockWidget(tr("Build Plate Objects"), this);
    m_modelsDock->setObjectName(QStringLiteral("modelsDock"));
    m_modelsDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_objectList = new MarcSLM::Presentation::SceneObjectListWidget(m_scene, m_undoStack, m_modelsDock);
    m_modelsDock->setWidget(m_objectList);
    addDockWidget(Qt::LeftDockWidgetArea, m_modelsDock);

    m_inspectorDock = new QDockWidget(tr("XYZ & Orientation Inspector"), this);
    m_inspectorDock->setObjectName(QStringLiteral("inspectorDock"));
    m_inspectorDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_transformInspector = new MarcSLM::Presentation::TransformInspectorWidget(m_scene, m_undoStack, m_inspectorDock);
    m_inspectorDock->setWidget(m_transformInspector);
    addDockWidget(Qt::RightDockWidgetArea, m_inspectorDock);

    m_logDock = new QDockWidget(tr("Operation Log"), this);
    m_logDock->setObjectName(QStringLiteral("logDock"));
    m_logDock->setAllowedAreas(Qt::BottomDockWidgetArea | Qt::TopDockWidgetArea);
    textEdit = new QTextEdit(m_logDock);
    textEdit->setObjectName(QStringLiteral("consoleLogEdit"));
    textEdit->setReadOnly(true);
    textEdit->append(tr("[OK] MarcSLM Console Ready"));
    m_logDock->setWidget(textEdit);
    addDockWidget(Qt::BottomDockWidgetArea, m_logDock);

    auto *status = statusBar();
    m_configStatusLabel = new QLabel(tr("Config: Not Set"), status);
    m_configStatusLabel->setObjectName(QStringLiteral("statusPill"));
    m_dllAbiStatusLabel = new QLabel(tr("ABI: checking"), status);
    m_dllAbiStatusLabel->setObjectName(QStringLiteral("statusPill"));
    m_modelCountLabel = new QLabel(tr("Build Plate: 0 parts"), status);
    m_modelCountLabel->setObjectName(QStringLiteral("statusPill"));
    m_coordLabel = new QLabel(tr("X 0.00  Y 0.00  Z 0.00"), status);
    m_coordLabel->setObjectName(QStringLiteral("statusCoordPill"));
    progressBar = new QProgressBar(status);
    progressBar->setObjectName(QStringLiteral("statusProgress"));
    progressBar->setRange(0, 100);
    progressBar->setVisible(false);
    status->addPermanentWidget(m_configStatusLabel);
    status->addPermanentWidget(m_dllAbiStatusLabel);
    status->addPermanentWidget(m_modelCountLabel);
    status->addPermanentWidget(progressBar);
    status->addPermanentWidget(m_coordLabel);

    connectSignalsAndSlots();
    applyApplicationTheme();

    this->setWindowTitle("MarcSLM - Professional 3D Model Slicer");
    this->setWindowIcon(QIcon(":/icons/app_icon.png"));

    statusBar()->showMessage("Ready");

    resize(1460, 920);
    setMinimumSize(1024, 680);
}

void MainWindow::createRibbonBar(QVBoxLayout *mainLayout, QWidget *centralWidget)
{
    QWidget *ribbonBar = new QWidget(centralWidget);
    ribbonBar->setObjectName(QStringLiteral("ribbonBar"));
    ribbonBar->setStyleSheet(
        "QWidget#ribbonBar {"
        "  background-color: #2C3E50;"
        "  border-bottom: 1px solid #34495E;"
        "}"
        "QWidget#ribbonBar QPushButton {"
        "  padding: 8px 14px;"
        "  font-size: 13px;"
        "  font-weight: 500;"
        "  background-color: #3498DB;"
        "  color: white;"
        "  border: none;"
        "  border-radius: 4px;"
        "  margin: 0px 3px;"
        "}"
        "QWidget#ribbonBar QPushButton:hover {"
        "  background-color: #2980B9;"
        "}"
        "QWidget#ribbonBar QPushButton:pressed {"
        "  background-color: #1F618D;"
        "}"
        "QWidget#ribbonBar QPushButton:disabled {"
        "  background-color: #95A5A6;"
        "  color: #7F8C8D;"
        "}"
        "QWidget#ribbonBar QCheckBox {"
        "  background-color: transparent;"
        "  color: #ECF0F1;"
        "  font-size: 12px;"
        "  font-weight: 500;"
        "  padding: 0px 6px;"
        "}"
        "QWidget#ribbonBar QComboBox {"
        "  background-color: #FFFFFF;"
        "  color: #2C3E50;"
        "  border: 1px solid #BDC3C7;"
        "  border-radius: 4px;"
        "  padding: 5px 10px;"
        "  font-size: 12px;"
        "  font-weight: 500;"
        "  min-width: 195px;"
        "}"
        "QWidget#ribbonBar QComboBox:hover {"
        "  border: 1px solid #3498DB;"
        "}"
        "QWidget#ribbonBar QComboBox::drop-down {"
        "  border: none;"
        "  width: 22px;"
        "}"
        "QWidget#ribbonBar QComboBox QAbstractItemView {"
        "  background-color: #FFFFFF;"
        "  color: #2C3E50;"
        "  border: 1px solid #BDC3C7;"
        "  selection-background-color: #3498DB;"
        "  selection-color: #FFFFFF;"
        "  outline: 0;"
        "}"
    );
    ribbonBar->setFixedHeight(55);

    QHBoxLayout *ribbonLayout = new QHBoxLayout(ribbonBar);
    ribbonLayout->setContentsMargins(12, 8, 12, 8);
    ribbonLayout->setSpacing(6);

    QLabel *logoLabel = new QLabel("MarcSLM", ribbonBar);
    logoLabel->setStyleSheet(
        "QLabel {"
        "  color: white;"
        "  font-size: 16px;"
        "  font-weight: 600;"
        "  padding: 0px 8px;"
        "}"
    );
    ribbonLayout->addWidget(logoLabel);

    QFrame *separator1 = new QFrame(ribbonBar);
    separator1->setFrameShape(QFrame::VLine);
    separator1->setStyleSheet("QFrame { color: #34495E; }");
    ribbonLayout->addWidget(separator1);

    btnSlice = new QPushButton(QStringLiteral("Slice"), ribbonBar);
    btnSlice->setToolTip(tr("Slice all visible parts and export .marc build file using current placement mode"));
    btnSlice->setStyleSheet(
        "QPushButton {"
        "  padding: 8px 22px;"
        "  font-size: 13px;"
        "  font-weight: 600;"
        "  background-color: #27AE60;"
        "  color: white;"
        "  border: none;"
        "  border-radius: 4px;"
        "  margin: 0px 3px;"
        "}"
        "QPushButton:hover { background-color: #229954; }"
        "QPushButton:pressed { background-color: #1E8449; }"
        "QPushButton:disabled { background-color: #95A5A6; color: #7F8C8D; }"
    );

    btnGenerateSupports = new QPushButton(QStringLiteral("Generate Supports"), ribbonBar);
    btnGenerateSupports->setToolTip(tr("Generate / update 3D support structures on the build plate (Ctrl+G)"));
    btnGenerateSupports->setStyleSheet(
        "QPushButton {"
        "  padding: 8px 16px;"
        "  font-size: 13px;"
        "  font-weight: 600;"
        "  background-color: #D35400;"
        "  color: white;"
        "  border: none;"
        "  border-radius: 4px;"
        "  margin: 0px 3px;"
        "}"
        "QPushButton:hover { background-color: #BA4A00; }"
        "QPushButton:pressed { background-color: #A04000; }"
        "QPushButton:disabled { background-color: #95A5A6; color: #7F8C8D; }"
    );

    chkAutoSupports = new QCheckBox(tr("Auto-Update Supports"), ribbonBar);
    chkAutoSupports->setToolTip(tr("Automatically regenerate 3D support preview (debounced) when parts move or rotate"));
    chkAutoSupports->setChecked(false);

    btnConfigIni = new QPushButton(QStringLiteral("Add Config JSON"), ribbonBar);
    btnConfigIni->setToolTip(tr("Load marc_build_config.json (JSONC supported)"));
    btnShowHatches = new QPushButton(QStringLiteral("Layer Preview"), ribbonBar);

    ribbonLayout->addWidget(btnSlice);
    ribbonLayout->addWidget(btnGenerateSupports);
    ribbonLayout->addWidget(chkAutoSupports);
    ribbonLayout->addWidget(btnConfigIni);
    ribbonLayout->addWidget(btnShowHatches);

    QFrame *separator2 = new QFrame(ribbonBar);
    separator2->setFrameShape(QFrame::VLine);
    separator2->setStyleSheet("QFrame { color: #34495E; }");
    ribbonLayout->addWidget(separator2);

    cmbPlacementMode = new QComboBox(ribbonBar);
    cmbPlacementMode->addItem(tr("Placement: GUI Explicit XYZ"), static_cast<int>(MARC_PLACEMENT_GUI_EXPLICIT_XYZ));
    cmbPlacementMode->addItem(tr("Placement: DLL Auto-Arrange"), static_cast<int>(MARC_PLACEMENT_AUTO_ARRANGE));
    cmbPlacementMode->setCurrentIndex(0);
    cmbPlacementMode->setToolTip(
        tr("GUI Explicit XYZ passes exact user-chosen build-plate (X, Y, Z) coordinates directly to the slicer DLL."));
    ribbonLayout->addWidget(cmbPlacementMode);

    btnSettings = new QPushButton(QStringLiteral("Settings"), ribbonBar);
    ribbonLayout->addWidget(btnSettings);

    ribbonLayout->addStretch();
    mainLayout->addWidget(ribbonBar);
}

void MainWindow::createLeftSidebar(QWidget *centralWidget, QHBoxLayout *horizontalLayout)
{
    leftSidebar = new QWidget(centralWidget);
    leftSidebar->setStyleSheet(
        "QWidget {"
        "  background-color: #F5F6FA;"
        "  border-right: 1px solid #ECF0F1;"
        "}"
        "QLabel {"
        "  color: #2C3E50;"
        "  font-weight: 600;"
        "  font-size: 12px;"
        "  padding: 8px 12px;"
        "}"
    );
    leftSidebar->setMinimumWidth(290);
    leftSidebar->setMaximumWidth(360);

    QVBoxLayout *leftSidebarLayout = new QVBoxLayout(leftSidebar);
    leftSidebarLayout->setContentsMargins(12, 12, 12, 12);
    leftSidebarLayout->setSpacing(10);

    QLabel *modelsLabel = new QLabel("MODELS", leftSidebar);
    modelsLabel->setStyleSheet(
        "QLabel { color: #2C3E50; font-weight: 700; font-size: 11px; letter-spacing: 1px; padding: 4px 0px; }"
    );
    leftSidebarLayout->addWidget(modelsLabel);

    QWidget *modelListContainer = new QWidget(leftSidebar);
    modelListContainer->setStyleSheet(
        "QWidget { background-color: white; border: 1px solid #ECF0F1; border-radius: 4px; }"
    );
    QVBoxLayout *modelListLayout = new QVBoxLayout(modelListContainer);
    modelListLayout->setContentsMargins(8, 8, 8, 8);
    modelListLayout->setSpacing(0);

    m_objectList = new MarcSLM::Presentation::SceneObjectListWidget(
        m_scene, m_undoStack, modelListContainer);
    connect(m_objectList, &MarcSLM::Presentation::SceneObjectListWidget::logMessage,
            this, &MainWindow::appendLogMessage);
    connect(m_objectList, &MarcSLM::Presentation::SceneObjectListWidget::importFilesRequested,
            this, &MainWindow::importModelFiles);
    connect(m_objectList, &MarcSLM::Presentation::SceneObjectListWidget::focusPartRequested,
            this, [this](int id) {
                if (m_viewport) m_viewport->focusPart(id);
            });
    connect(m_objectList, &MarcSLM::Presentation::SceneObjectListWidget::generateSupportsForPartRequested,
            this, [this](int partId) {
                if (m_supportController) {
                    m_supportController->requestSupportPreview(partId, true);
                }
            });
    connect(m_objectList, &MarcSLM::Presentation::SceneObjectListWidget::loadSupportStlForPartRequested,
            this, [this](int partId, const QString& stlPath) {
                if (m_supportController) {
                    m_supportController->loadSupportStlForPart(partId, stlPath);
                }
            });
    connect(m_objectList, &MarcSLM::Presentation::SceneObjectListWidget::editPartParametersRequested,
            this, &MainWindow::openPartParametersDialog);
    modelListLayout->addWidget(m_objectList);
    modelListContainer->setLayout(modelListLayout);
    leftSidebarLayout->addWidget(modelListContainer, 1);

    QLabel *statusLabel = new QLabel("OPERATION STATUS", leftSidebar);
    statusLabel->setStyleSheet(
        "QLabel { color: #2C3E50; font-weight: 700; font-size: 11px; letter-spacing: 1px; padding: 4px 0px; }"
    );
    leftSidebarLayout->addWidget(statusLabel);

    progressBar = new QProgressBar(leftSidebar);
    progressBar->setOrientation(Qt::Horizontal);
    progressBar->setMinimumHeight(24);
    progressBar->setRange(0, 0);
    progressBar->setVisible(false);
    progressBar->setTextVisible(true);
    progressBar->setStyleSheet(
        "QProgressBar {"
        "  border: 1px solid #BDC3C7;"
        "  background-color: #ECF0F1;"
        "  border-radius: 4px;"
        "  text-align: center;"
        "  color: #2C3E50;"
        "  font-size: 11px;"
        "  font-weight: 500;"
        "  padding: 2px;"
        "}"
        "QProgressBar::chunk {"
        "  background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #3498DB, stop:1 #2980B9);"
        "  border-radius: 3px;"
        "}"
    );
    leftSidebarLayout->addWidget(progressBar);

    QLabel *statsLabel = new QLabel("BUILD ENVIRONMENT", leftSidebar);
    statsLabel->setStyleSheet(
        "QLabel { color: #2C3E50; font-weight: 700; font-size: 11px; letter-spacing: 1px; padding: 4px 0px; }"
    );
    leftSidebarLayout->addWidget(statsLabel);

    QWidget *statsContainer = new QWidget(leftSidebar);
    statsContainer->setStyleSheet(
        "QWidget { background-color: white; border: 1px solid #ECF0F1; border-radius: 4px; }"
    );
    QGridLayout *statsLayout = new QGridLayout(statsContainer);
    statsLayout->setContentsMargins(8, 8, 8, 8);
    statsLayout->setSpacing(6);

    QLabel *countLbl = new QLabel("Models:", statsContainer);
    countLbl->setStyleSheet("QLabel { color: #7F8C8D; font-size: 11px; padding: 2px; }");
    m_modelCountLabel = new QLabel("0", statsContainer);
    m_modelCountLabel->setStyleSheet("QLabel { color: #2C3E50; font-weight: 600; font-size: 12px; padding: 2px; }");
    statsLayout->addWidget(countLbl, 0, 0);
    statsLayout->addWidget(m_modelCountLabel, 0, 1, Qt::AlignRight);

    QLabel *configLbl = new QLabel("Config:", statsContainer);
    configLbl->setStyleSheet("QLabel { color: #7F8C8D; font-size: 11px; padding: 2px; }");
    m_configStatusLabel = new QLabel("Not Set", statsContainer);
    m_configStatusLabel->setStyleSheet("QLabel { color: #E74C3C; font-weight: 600; font-size: 11px; padding: 2px; }");
    statsLayout->addWidget(configLbl, 1, 0);
    statsLayout->addWidget(m_configStatusLabel, 1, 1, Qt::AlignRight);

    QLabel *abiLbl = new QLabel("Slicer DLL:", statsContainer);
    abiLbl->setStyleSheet("QLabel { color: #7F8C8D; font-size: 11px; padding: 2px; }");
    m_dllAbiStatusLabel = new QLabel("Probing...", statsContainer);
    m_dllAbiStatusLabel->setStyleSheet("QLabel { color: #7F8C8D; font-weight: 600; font-size: 11px; padding: 2px; }");
    statsLayout->addWidget(abiLbl, 2, 0);
    statsLayout->addWidget(m_dllAbiStatusLabel, 2, 1, Qt::AlignRight);

    statsContainer->setLayout(statsLayout);
    leftSidebarLayout->addWidget(statsContainer);

    leftSidebar->setLayout(leftSidebarLayout);
    horizontalLayout->addWidget(leftSidebar, 0);
}

void MainWindow::createContentArea(QWidget *centralWidget, QHBoxLayout *horizontalLayout)
{
    contentArea = new QWidget(centralWidget);
    contentArea->setStyleSheet("QWidget { background-color: #FFFFFF; border: none; }");
    contentArea->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    QVBoxLayout *contentLayout = new QVBoxLayout(contentArea);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);

    QWidget *viewportHeader = new QWidget(contentArea);
    viewportHeader->setStyleSheet(
        "QWidget { background-color: #F5F6FA; border-bottom: 1px solid #ECF0F1; }"
        "QLabel { color: #2C3E50; font-weight: 600; }"
    );
    viewportHeader->setFixedHeight(45);

    QHBoxLayout *headerLayout = new QHBoxLayout(viewportHeader);
    headerLayout->setContentsMargins(12, 0, 12, 0);
    headerLayout->setSpacing(8);

    QLabel *viewportLabel = new QLabel("3D VIEWPORT", viewportHeader);
    viewportLabel->setStyleSheet("QLabel { color: #2C3E50; font-weight: 700; font-size: 11px; }");
    headerLayout->addWidget(viewportLabel);

    QWidget *viewModeContainer = new QWidget(viewportHeader);
    QHBoxLayout *viewModeLayout = new QHBoxLayout(viewModeContainer);
    viewModeLayout->setContentsMargins(0, 0, 0, 0);
    viewModeLayout->setSpacing(3);

    auto addModeButton = [this, viewModeContainer, viewModeLayout](
                             const QString& text, const QString& tooltip,
                             MarcSLM::Infrastructure::GizmoMode mode) {
        auto* button = new QPushButton(text, viewModeContainer);
        button->setFixedSize(30, 28);
        button->setToolTip(tooltip);
        viewModeLayout->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, mode]() {
            if (m_viewport) m_viewport->setMode(mode);
        });
    };
    addModeButton("Q", tr("Select Mode (Q)"), MarcSLM::Infrastructure::GizmoMode::Select);
    addModeButton("T", tr("Translate Mode (T)"), MarcSLM::Infrastructure::GizmoMode::Translate);
    addModeButton("R", tr("Rotate Mode (R)"), MarcSLM::Infrastructure::GizmoMode::Rotate);
    addModeButton("F", tr("Lay Flat Mode (F)"), MarcSLM::Infrastructure::GizmoMode::LayFlat);

    auto addCameraButton = [this, viewModeContainer, viewModeLayout](
                               const QString& text, const QString& tooltip,
                               MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset preset) {
        auto* button = new QPushButton(text, viewModeContainer);
        button->setFixedSize(38, 28);
        button->setToolTip(tooltip);
        viewModeLayout->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, preset]() {
            if (m_viewport) m_viewport->setCameraPreset(preset);
        });
    };
    addCameraButton("Iso", tr("Isometric View (0)"),
                    MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Isometric);
    addCameraButton("Top", tr("Top View (1)"),
                    MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Top);
    addCameraButton("Front", tr("Front View (2)"),
                    MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Front);
    addCameraButton("Back", tr("Back View (3)"),
                    MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Back);
    addCameraButton("Left", tr("Left View (4)"),
                    MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Left);
    addCameraButton("Right", tr("Right View (5)"),
                    MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Right);

    auto* fitButton = new QPushButton("Fit", viewModeContainer);
    fitButton->setFixedSize(36, 28);
    fitButton->setToolTip(tr("Fit All (Space)"));
    viewModeLayout->addWidget(fitButton);
    connect(fitButton, &QPushButton::clicked, this, [this]() {
        if (m_viewport) m_viewport->fitAll();
    });

    viewModeContainer->setLayout(viewModeLayout);
    headerLayout->addWidget(viewModeContainer);

    headerLayout->addStretch();

    // Support visualization toolbar controls inside viewport header
    btnToggleSupportsVis = new QPushButton(tr("Supports: ON"), viewportHeader);
    btnToggleSupportsVis->setCheckable(true);
    btnToggleSupportsVis->setChecked(true);
    btnToggleSupportsVis->setFixedHeight(28);
    btnToggleSupportsVis->setToolTip(tr("Show or hide all 3D support structures in the viewport"));
    headerLayout->addWidget(btnToggleSupportsVis);

    cmbSupportStyle = new QComboBox(viewportHeader);
    cmbSupportStyle->addItem(tr("Translucent"));
    cmbSupportStyle->addItem(tr("Solid"));
    cmbSupportStyle->addItem(tr("Wireframe"));
    cmbSupportStyle->setFixedHeight(28);
    cmbSupportStyle->setToolTip(tr("3D support mesh rendering style"));
    cmbSupportStyle->setStyleSheet(
        "QComboBox {"
        "  background-color: #FFFFFF;"
        "  color: #2C3E50;"
        "  border: 1px solid #BDC3C7;"
        "  border-radius: 4px;"
        "  padding: 2px 8px;"
        "  font-size: 11px;"
        "  min-width: 96px;"
        "}"
        "QComboBox:hover { border: 1px solid #3498DB; }"
        "QComboBox QAbstractItemView {"
        "  background-color: #FFFFFF;"
        "  color: #2C3E50;"
        "  border: 1px solid #BDC3C7;"
        "  selection-background-color: #3498DB;"
        "  selection-color: #FFFFFF;"
        "  outline: 0;"
        "}"
    );
    headerLayout->addWidget(cmbSupportStyle);

    sldSupportOpacity = new QSlider(Qt::Horizontal, viewportHeader);
    sldSupportOpacity->setRange(15, 100);
    sldSupportOpacity->setValue(72);
    sldSupportOpacity->setFixedWidth(72);
    sldSupportOpacity->setToolTip(tr("Support mesh opacity (15% - 100%)"));
    headerLayout->addWidget(sldSupportOpacity);

    viewportHeader->setLayout(headerLayout);
    contentLayout->addWidget(viewportHeader);

    // Viewport area
    QWidget *viewportContainer = new QWidget(contentArea);
    viewportContainer->setStyleSheet("QWidget { background-color: #FFFFFF; border: none; }");

    viewerLayout = new QVBoxLayout(viewportContainer);
    viewerLayout->setContentsMargins(0, 0, 0, 0);
    viewerLayout->setSpacing(0);

    m_viewport = new MarcSLM::Infrastructure::BuildPlateViewport(m_scene, m_undoStack, viewportContainer);
    m_viewport->setStyleSheet("QWidget { border: none; background-color: #FFFFFF; }");
    m_viewport->setCommitTransformsCallback(
        [this](const auto& before, const auto& after, const QString& text) {
            if (m_undoStack) {
                m_undoStack->push(new MarcSLM::Presentation::TransformPartsCommand(
                    m_scene, before, after, text, true));
            }
        });
    m_viewport->setLayFlatCallback([this](int id, const MarcSLM::Scene::Vec3& normal) {
        const auto* part = m_scene ? m_scene->part(id) : nullptr;
        if (!part || !m_undoStack) return;
        const auto next = m_scene->computeLayFlatTransform(id, normal);
        m_undoStack->push(new MarcSLM::Presentation::TransformPartsCommand(
            m_scene, {{id, part->transform}}, {{id, next}}, tr("Lay Flat")));
    });
    connect(m_viewport, &MarcSLM::Infrastructure::BuildPlateViewport::logMessage,
            this, &MainWindow::appendLogMessage);
    connect(m_viewport, &MarcSLM::Infrastructure::BuildPlateViewport::filesDropped,
            this, &MainWindow::importModelFiles);
    viewerLayout->addWidget(m_viewport);
    viewportContainer->setLayout(viewerLayout);
    contentLayout->addWidget(viewportContainer, 1);

    // Status bar at bottom of viewport
    QWidget *viewportStatusBar = new QWidget(contentArea);
    viewportStatusBar->setStyleSheet(
        "QWidget { background-color: #F5F6FA; border-top: 1px solid #ECF0F1; }"
        "QLabel { color: #7F8C8D; font-size: 11px; }"
    );
    viewportStatusBar->setFixedHeight(28);

    QHBoxLayout *statusLayout = new QHBoxLayout(viewportStatusBar);
    statusLayout->setContentsMargins(16, 0, 16, 0);
    statusLayout->setSpacing(12);

    QLabel *viewInfoLabel = new QLabel(
        "Q Select  T Move  R Rotate  F Lay Flat  |  Ctrl+G Supports  |  Space Fit", viewportStatusBar);
    viewInfoLabel->setStyleSheet("QLabel { color: #7F8C8D; font-size: 11px; }");
    statusLayout->addWidget(viewInfoLabel);
    m_sceneStatusLabel = new QLabel(m_scene->validationSummaryText(), viewportStatusBar);
    statusLayout->addWidget(m_sceneStatusLabel);
    statusLayout->addStretch();

    m_coordLabel = new QLabel("X: 0.00 | Y: 0.00 | Z: 0.00", viewportStatusBar);
    m_coordLabel->setStyleSheet(
        "QLabel { color: #2C3E50; font-size: 11px; font-family: 'Consolas', monospace; padding: 0px 8px; }"
    );
    statusLayout->addWidget(m_coordLabel);
    connect(m_viewport, &MarcSLM::Infrastructure::BuildPlateViewport::worldCoordinateChanged,
            this, [this](double x, double y, double z) {
                if (m_coordLabel) {
                    m_coordLabel->setText(QString("X: %1 | Y: %2 | Z: %3")
                        .arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(z, 0, 'f', 2));
                }
            });
    connect(m_scene, &MarcSLM::Scene::BuildPlateScene::validationChanged, this, [this]() {
        if (m_sceneStatusLabel) m_sceneStatusLabel->setText(m_scene->validationSummaryText());
        updateSidebarStatistics();
    });

    viewportStatusBar->setLayout(statusLayout);
    contentLayout->addWidget(viewportStatusBar);

    contentArea->setLayout(contentLayout);
    horizontalLayout->addWidget(contentArea, 1);
}

void MainWindow::createRightSidebar(QWidget *centralWidget, QHBoxLayout *horizontalLayout)
{
    QWidget *rightSidebar = new QWidget(centralWidget);
    rightSidebar->setStyleSheet(
        "QWidget { background-color: #F5F6FA; border-left: 1px solid #ECF0F1; }"
        "QLabel { color: #2C3E50; font-weight: 700; font-size: 11px; letter-spacing: 1px; }"
    );
    rightSidebar->setMinimumWidth(320);
    rightSidebar->setMaximumWidth(450);

    QVBoxLayout *rightSidebarLayout = new QVBoxLayout(rightSidebar);
    rightSidebarLayout->setContentsMargins(12, 12, 12, 12);
    rightSidebarLayout->setSpacing(10);

    QLabel *transformLabel = new QLabel(tr("BUILD-PLATE XYZ & ORIENTATION"), rightSidebar);
    transformLabel->setStyleSheet("QLabel { color: #2C3E50; font-size: 11px; font-weight: 700; }");
    rightSidebarLayout->addWidget(transformLabel);
    m_transformInspector = new MarcSLM::Presentation::TransformInspectorWidget(
        m_scene, m_undoStack, rightSidebar);
    m_transformInspector->setMaximumHeight(470);
    connect(m_transformInspector, &MarcSLM::Presentation::TransformInspectorWidget::editPartParametersRequested,
            this, &MainWindow::openPartParametersDialog);
    rightSidebarLayout->addWidget(m_transformInspector);

    QLabel *consoleLabel = new QLabel("OPERATION LOG", rightSidebar);
    consoleLabel->setStyleSheet(
        "QLabel { color: #2C3E50; font-weight: 700; font-size: 11px; letter-spacing: 1px; }"
    );
    rightSidebarLayout->addWidget(consoleLabel);

    QWidget *consoleContainer = new QWidget(rightSidebar);
    consoleContainer->setStyleSheet(
        "QWidget { background-color: #1E1E1E; border: 1px solid #ECF0F1; border-radius: 4px; }"
    );
    QVBoxLayout *consoleLayout = new QVBoxLayout(consoleContainer);
    consoleLayout->setContentsMargins(0, 0, 0, 0);
    consoleLayout->setSpacing(0);

    textEdit = new QTextEdit(consoleContainer);
    textEdit->setReadOnly(true);
    textEdit->setStyleSheet(
        "QTextEdit {"
        "  background-color: #1E1E1E;"
        "  color: #D4D4D4;"
        "  border: none;"
        "  font-family: 'Consolas', 'Monaco', 'Courier New', monospace;"
        "  font-size: 11px;"
        "  padding: 8px;"
        "  margin: 0px;"
        "}"
        "QScrollBar:vertical { width: 10px; background-color: #252526; border: none; }"
        "QScrollBar::handle:vertical { background-color: #464647; border-radius: 5px; min-height: 20px; }"
        "QScrollBar::handle:vertical:hover { background-color: #5A5A5A; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"
    );

    textEdit->setText("");
    textEdit->append("<span style='color: #4EC9B0;'>[OK]</span> <span style='color: #9CDCFE;'>MarcSLM Console Ready</span>");
    textEdit->append("<span style='color: #858585;'>──────────────────────────────</span>");

    consoleLayout->addWidget(textEdit);
    consoleContainer->setLayout(consoleLayout);
    rightSidebarLayout->addWidget(consoleContainer, 1);

    QLabel *actionsLabel = new QLabel("QUICK ACTIONS", rightSidebar);
    actionsLabel->setStyleSheet(
        "QLabel { color: #2C3E50; font-weight: 700; font-size: 11px; letter-spacing: 1px; padding: 4px 0px; }"
    );
    rightSidebarLayout->addWidget(actionsLabel);

    QWidget *actionsContainer = new QWidget(rightSidebar);
    actionsContainer->setStyleSheet(
        "QWidget { background-color: white; border: 1px solid #ECF0F1; border-radius: 4px; }"
    );
    QVBoxLayout *actionsLayout = new QVBoxLayout(actionsContainer);
    actionsLayout->setContentsMargins(8, 8, 8, 8);
    actionsLayout->setSpacing(6);

    const QString actionBtnStyle =
        "QPushButton {"
        "  padding: 6px 10px;"
        "  font-size: 11px;"
        "  background-color: #ECF0F1;"
        "  color: #2C3E50;"
        "  border: 1px solid #BDC3C7;"
        "  border-radius: 3px;"
        "}"
        "QPushButton:hover { background-color: #D5DBDB; }"
        "QPushButton:pressed { background-color: #BDC3C7; }";

    auto *clearSupportsBtn = new QPushButton(tr("Clear All 3D Supports"), actionsContainer);
    clearSupportsBtn->setStyleSheet(actionBtnStyle);
    connect(clearSupportsBtn, &QPushButton::clicked, this, [this]() {
        if (m_scene) {
            m_scene->clearAllSupports();
            appendLogMessage(tr("-Cleared all 3D support meshes from viewport."));
        }
    });
    actionsLayout->addWidget(clearSupportsBtn);

    auto *clearLogBtn = new QPushButton(tr("Clear Log"), actionsContainer);
    clearLogBtn->setStyleSheet(actionBtnStyle);
    connect(clearLogBtn, &QPushButton::clicked, textEdit, &QTextEdit::clear);
    actionsLayout->addWidget(clearLogBtn);

    actionsContainer->setLayout(actionsLayout);
    rightSidebarLayout->addWidget(actionsContainer);

    rightSidebar->setLayout(rightSidebarLayout);
    horizontalLayout->addWidget(rightSidebar, 0);
}

void MainWindow::connectSignalsAndSlots()
{
    if (m_ribbon) {
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::addModelsRequested,
                this, &MainWindow::onLoadSTLModelsRequested);
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::loadConfigJsonRequested,
                this, &MainWindow::onLoadBuildConfigurationRequested);
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::clearBuildPlateRequested,
                this, [this]() {
                    if (!m_scene || !m_undoStack || m_scene->isEmpty()) return;
                    if (QMessageBox::question(this, tr("Clear Build Plate"),
                                              tr("Remove all %1 parts from the build plate? This can be undone.")
                                                  .arg(m_scene->partCount())) != QMessageBox::Yes) return;
                    QList<int> ids;
                    for (const auto *part : m_scene->allPartsOrdered()) if (part) ids.append(part->id);
                    m_undoStack->push(new MarcSLM::Presentation::RemovePartsCommand(m_scene, ids));
                });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::openGlobalSettingsRequested,
                this, [this](int tabIndex) {
                    onSettingsButtonClicked();
                    if (m_globalSettingsDialog) {
                        m_globalSettingsDialog->openWithContext(
                            m_scene ? m_scene->globalConfig() : MarcSLM::Config::BuildConfig{},
                            buildConfigFilePath.empty() ? QString() : QString::fromStdWString(buildConfigFilePath.wstring()),
                            m_scene ? m_scene->activeModelDirectory() : QString(), tabIndex);
                    }
                });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::exitRequested,
                this, &QWidget::close);
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::sliceRequested,
                this, &MainWindow::onSliceButtonClicked);
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::generateSupportsRequested,
                this, &MainWindow::onGenerateSupportsButtonClicked);
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::layerPreviewRequested,
                this, &MainWindow::onLayerViewerRequested);
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::openOutputFolderRequested,
                this, [this]() {
                    const QString output = QCoreApplication::applicationDirPath() + QStringLiteral("/OutPut");
                    QDir().mkpath(output);
                    QDesktopServices::openUrl(QUrl::fromLocalFile(output));
                });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::autoUpdateSupportsToggled,
                m_supportController, &MarcSLM::Infrastructure::SupportPreviewController::setAutoUpdateEnabled);
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::supportsVisibilityToggled,
                this, [this](bool visible) { if (m_viewport) m_viewport->setGlobalSupportsVisible(visible); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::supportDisplayStyleChanged,
                this, [this](MarcSLM::Infrastructure::SupportDisplayStyle style) {
                    if (m_viewport) m_viewport->setSupportDisplayStyle(style);
                });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::supportOpacityChanged,
                this, [this](double opacity) { if (m_viewport) m_viewport->setSupportOpacity(opacity); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::placementModeChanged,
                this, [this](MarcPlacementMode mode) {
                    m_placementMode = mode;
                    if (m_supportController) m_supportController->setPlacementMode(mode);
                });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::gizmoModeSelected,
                this, [this](MarcSLM::Infrastructure::GizmoMode mode) { if (m_viewport) m_viewport->setMode(mode); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::fitAllRequested,
                this, [this]() { if (m_viewport) m_viewport->fitAll(); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::focusSelectedRequested,
                this, [this]() { if (m_viewport && m_scene && !m_scene->selectedPartIds().isEmpty())
                    m_viewport->focusPart(m_scene->selectedPartIds().back()); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::cameraPresetRequested,
                this, [this](auto preset) { if (m_viewport) m_viewport->setCameraPreset(preset); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::clearLogRequested,
                this, [this]() { if (textEdit) textEdit->clear(); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::toggleThemeRequested,
                this, [this]() { MarcSLM::Presentation::ThemeManager::instance().toggleTheme(); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::clearAllSupportsRequested,
                this, [this]() { if (m_scene) m_scene->clearAllSupports(); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::selectAllRequested,
                this, [this]() { if (m_scene) m_scene->selectAll(); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::clearSelectionRequested,
                this, [this]() { if (m_scene) m_scene->clearSelection(); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::duplicateSelectedRequested,
                m_objectList, &MarcSLM::Presentation::SceneObjectListWidget::duplicateSelection);
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::deleteSelectedRequested,
                m_objectList, &MarcSLM::Presentation::SceneObjectListWidget::deleteSelection);
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::autoArrangeRequested,
                m_objectList, &MarcSLM::Presentation::SceneObjectListWidget::autoArrange);
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::editPartParametersRequested,
                this, [this]() { if (m_scene) openPartParametersDialog(m_scene->selectedPartIds()); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::seatOnPlateRequested,
                m_transformInspector, &MarcSLM::Presentation::TransformInspectorWidget::seatSelectedOnPlate);
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::centerOnPlateRequested,
                m_transformInspector, &MarcSLM::Presentation::TransformInspectorWidget::centerSelectedOnPlate);
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::resetRotationRequested,
                m_transformInspector, &MarcSLM::Presentation::TransformInspectorWidget::resetSelectedOrientation);
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::cancelJobRequested,
                this, [this]() {
                    if (m_apiService) m_apiService->cancelActiveOperation();
                    if (m_supportController) m_supportController->requestCancel();
                });
    }

    if (m_viewport) {
        connect(m_viewport, &MarcSLM::Infrastructure::BuildPlateViewport::gizmoModeChanged,
                this, [this](auto mode) { if (m_ribbon) m_ribbon->setActiveGizmoMode(mode); });
        connect(m_viewport, &MarcSLM::Infrastructure::BuildPlateViewport::worldCoordinateChanged,
                this, [this](double x, double y, double z) {
                    if (m_coordLabel) m_coordLabel->setText(QStringLiteral("X %1  Y %2  Z %3")
                        .arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(z, 0, 'f', 2));
                });
    }

    if (m_ribbon && m_undoStack) {
        QAction *undo = m_undoStack->createUndoAction(this, tr("Undo"));
        undo->setShortcut(QKeySequence::Undo);
        QAction *redo = m_undoStack->createRedoAction(this, tr("Redo"));
        redo->setShortcut(QKeySequence::Redo);
        addAction(undo);
        addAction(redo);
        m_ribbon->bindUndoRedoActions(undo, redo);
    }
    if (m_ribbon) {
        m_ribbon->bindDockViewActions(m_modelsDock->toggleViewAction(),
                                      m_inspectorDock->toggleViewAction(),
                                      m_logDock->toggleViewAction());
    }
    if (btnMenu) {
        connect(btnMenu, &QPushButton::clicked, this, &MainWindow::onToggleSidebarClicked);
    }
    connect(btnSettings, &QPushButton::clicked, this, &MainWindow::onSettingsButtonClicked);
    connect(btnConfigIni, &QPushButton::clicked, this, &MainWindow::onAddConfigsButtonClicked);
    connect(btnShowHatches, &QPushButton::clicked, this, &MainWindow::onShowHatchesButtonClicked);

    if (btnSlice) {
        connect(btnSlice, &QPushButton::clicked, this, &MainWindow::onSliceButtonClicked);
    }
    if (btnGenerateSupports) {
        connect(btnGenerateSupports, &QPushButton::clicked, this, &MainWindow::onGenerateSupportsButtonClicked);
    }
    if (chkAutoSupports && m_supportController) {
        connect(chkAutoSupports, &QCheckBox::toggled,
                m_supportController, &MarcSLM::Infrastructure::SupportPreviewController::setAutoUpdateEnabled);
    }
    if (cmbPlacementMode) {
        connect(cmbPlacementMode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
            m_placementMode = (index == 0) ? MARC_PLACEMENT_GUI_EXPLICIT_XYZ : MARC_PLACEMENT_AUTO_ARRANGE;
            if (m_supportController) {
                m_supportController->setPlacementMode(m_placementMode);
            }
            appendLogMessage(m_placementMode == MARC_PLACEMENT_GUI_EXPLICIT_XYZ
                                 ? tr("-Placement mode set to GUI Explicit XYZ (authoritative user coordinates).")
                                 : tr("-Placement mode set to DLL Auto-Arrange."));
        });
    }

    // Viewport support visual controls
    if (btnToggleSupportsVis && m_viewport) {
        connect(btnToggleSupportsVis, &QPushButton::toggled, this, [this](bool checked) {
            btnToggleSupportsVis->setText(checked ? tr("Supports: ON") : tr("Supports: OFF"));
            if (m_viewport) {
                m_viewport->setGlobalSupportsVisible(checked);
            }
        });
    }
    if (cmbSupportStyle && m_viewport) {
        connect(cmbSupportStyle, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
            if (!m_viewport) return;
            using Style = MarcSLM::Infrastructure::SupportDisplayStyle;
            const Style st = (idx == 1) ? Style::Solid : (idx == 2) ? Style::Wireframe : Style::Translucent;
            m_viewport->setSupportDisplayStyle(st);
            if (sldSupportOpacity) {
                sldSupportOpacity->setEnabled(st == Style::Translucent);
            }
        });
    }
    if (sldSupportOpacity && m_viewport) {
        connect(sldSupportOpacity, &QSlider::valueChanged, this, [this](int val) {
            if (m_viewport) {
                m_viewport->setSupportOpacity(static_cast<double>(val) / 100.0);
            }
        });
    }

    // SupportPreviewController signals
    if (m_supportController) {
        connect(m_supportController, &MarcSLM::Infrastructure::SupportPreviewController::logMessage,
                this, &MainWindow::appendLogMessage);
        connect(m_supportController, &MarcSLM::Infrastructure::SupportPreviewController::progressChanged,
                this, [this](const QString& message, int percent) {
                    updateProgressDisplay(message, percent);
                    if (m_ribbon) m_ribbon->updateJobBusyState(!m_sliceThread.isNull(), true);
                });
        connect(m_supportController, &MarcSLM::Infrastructure::SupportPreviewController::busyChanged,
                this, [this](bool busy) {
                    if (m_ribbon) m_ribbon->updateJobBusyState(!m_sliceThread.isNull(), busy);
                    if (btnGenerateSupports) {
                        btnGenerateSupports->setEnabled(!busy && m_sliceThread == nullptr);
                    }
                    if (progressBar && !busy && m_sliceThread == nullptr) {
                        progressBar->setVisible(false);
                    }
                });
        connect(m_supportController, &MarcSLM::Infrastructure::SupportPreviewController::previewFinished,
                this, [this](bool ok, const QString& summary) {
                    statusBar()->showMessage(summary, 6000);
                    if (!ok && m_sliceThread == nullptr && progressBar) {
                        progressBar->setVisible(false);
                    }
                });
    }

    // Scene signals updating sidebar stats
    if (m_scene) {
        connect(m_scene, &MarcSLM::Scene::BuildPlateScene::partAdded, this, [this](int) { updateSidebarStatistics(); });
        connect(m_scene, &MarcSLM::Scene::BuildPlateScene::partRemoved, this, [this](int) { updateSidebarStatistics(); });
        connect(m_scene, &MarcSLM::Scene::BuildPlateScene::sceneCleared, this, &MainWindow::updateSidebarStatistics);
        connect(m_scene, &MarcSLM::Scene::BuildPlateScene::selectionChanged, this,
                [this](const QList<int>&) { updateSidebarStatistics(); });
        connect(m_scene, &MarcSLM::Scene::BuildPlateScene::partSupportChanged, this,
                [this](int) { updateSidebarStatistics(); });
    }

    if (m_undoStack) {
        QAction* undoAction = m_undoStack->createUndoAction(this, tr("Undo"));
        undoAction->setShortcut(QKeySequence::Undo);
        addAction(undoAction);
        QAction* redoAction = m_undoStack->createRedoAction(this, tr("Redo"));
        redoAction->setShortcut(QKeySequence::Redo);
        addAction(redoAction);
    }

    auto addShortcut = [this](const QKeySequence& sequence, const QString& text, const auto& callback) {
        auto* action = new QAction(text, this);
        action->setShortcut(sequence);
        action->setShortcutContext(Qt::WindowShortcut);
        connect(action, &QAction::triggered, this, callback);
        addAction(action);
    };
    addShortcut(QKeySequence(QStringLiteral("Ctrl+O")), tr("Add STL Models"), [this]() { onLoadSTLModelsRequested(); });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+B")), tr("Slice and Export"), [this]() { onSliceButtonClicked(); });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+L")), tr("Layer Preview"), [this]() { onLayerViewerRequested(); });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+,")), tr("Global Settings"), [this]() { onSettingsButtonClicked(); });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+F1")), tr("Collapse Ribbon"), [this]() {
        if (m_ribbon) m_ribbon->setRibbonCollapsed(!m_ribbon->isRibbonCollapsed());
    });
    addShortcut(QKeySequence("Q"), tr("Select Mode"), [this]() {
        if (m_viewport) m_viewport->setMode(MarcSLM::Infrastructure::GizmoMode::Select);
    });
    addShortcut(QKeySequence("T"), tr("Translate Mode"), [this]() {
        if (m_viewport) m_viewport->setMode(MarcSLM::Infrastructure::GizmoMode::Translate);
    });
    addShortcut(QKeySequence("R"), tr("Rotate Mode"), [this]() {
        if (m_viewport) m_viewport->setMode(MarcSLM::Infrastructure::GizmoMode::Rotate);
    });
    addShortcut(QKeySequence("F"), tr("Lay Flat Mode"), [this]() {
        if (m_viewport) m_viewport->setMode(MarcSLM::Infrastructure::GizmoMode::LayFlat);
    });
    addShortcut(QKeySequence("Z"), tr("Focus Selected Part"), [this]() {
        if (m_viewport && m_scene && !m_scene->selectedPartIds().isEmpty()) {
            m_viewport->focusPart(m_scene->selectedPartIds().back());
        }
    });
    addShortcut(QKeySequence("Ctrl+G"), tr("Generate Supports"), [this]() {
        onGenerateSupportsButtonClicked();
    });
    addShortcut(QKeySequence("Ctrl+P"), tr("Edit Selected Part Parameters"), [this]() {
        if (m_scene && !m_scene->selectedPartIds().isEmpty()) {
            openPartParametersDialog(m_scene->selectedPartIds());
        }
    });

    const std::array<std::pair<QString, MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset>, 6> cameras = {{
        {"0", MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Isometric},
        {"1", MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Top},
        {"2", MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Front},
        {"3", MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Back},
        {"4", MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Left},
        {"5", MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Right}
    }};
    for (const auto& camera : cameras) {
        addShortcut(QKeySequence(camera.first), tr("Camera Preset"), [this, preset = camera.second]() {
            if (m_viewport) m_viewport->setCameraPreset(preset);
        });
    }
    addShortcut(QKeySequence(Qt::Key_Space), tr("Fit All"), [this]() {
        if (m_viewport) m_viewport->fitAll();
    });
}

void MainWindow::applyStylesheets()
{
    this->setStyleSheet(
        "QMainWindow { background-color: #FFFFFF; }"
        "QMessageBox, QFileDialog { background-color: #FFFFFF; }"
        "QMessageBox QLabel, QFileDialog QLabel { color: #2C3E50; }"
        "QPushButton { padding: 6px 12px; border-radius: 4px; font-weight: 500; }"
        "QComboBox {"
        "  background-color: #FFFFFF;"
        "  color: #2C3E50;"
        "  border: 1px solid #BDC3C7;"
        "  border-radius: 4px;"
        "  padding: 3px 8px;"
        "}"
        "QComboBox QAbstractItemView {"
        "  background-color: #FFFFFF;"
        "  color: #2C3E50;"
        "  border: 1px solid #BDC3C7;"
        "  selection-background-color: #3498DB;"
        "  selection-color: #FFFFFF;"
        "  outline: 0;"
        "}"
        "QMenu {"
        "  background-color: #FFFFFF;"
        "  color: #2C3E50;"
        "  border: 1px solid #BDC3C7;"
        "  padding: 4px 0px;"
        "}"
        "QMenu::item {"
        "  background-color: transparent;"
        "  color: #2C3E50;"
        "  padding: 6px 20px;"
        "}"
        "QMenu::item:selected {"
        "  background-color: #3498DB;"
        "  color: #FFFFFF;"
        "}"
        "QMenu::item:disabled {"
        "  color: #95A5A6;"
        "}"
        "QMenu::separator {"
        "  height: 1px;"
        "  background-color: #ECF0F1;"
        "  margin: 4px 8px;"
        "}"
    );
}

void MainWindow::applyApplicationTheme()
{
    auto &theme = MarcSLM::Presentation::ThemeManager::instance();
    theme.applySavedTheme();
    connect(&theme, &MarcSLM::Presentation::ThemeManager::themeChanged,
            this, [this](MarcSLM::Presentation::AppTheme selected) {
                qApp->setStyleSheet(MarcSLM::Presentation::ThemeManager::buildStylesheet(selected));
                const bool dark = selected == MarcSLM::Presentation::AppTheme::MidnightDark;
                if (m_viewport) m_viewport->applyVisualTheme(dark);
                if (m_ribbon) m_ribbon->refreshThemeIndicators(dark);
            });
    qApp->setStyleSheet(MarcSLM::Presentation::ThemeManager::buildStylesheet(theme.currentTheme()));
    m_viewport->applyVisualTheme(theme.isDark());
    m_ribbon->refreshThemeIndicators(theme.isDark());
}

void MainWindow::restoreWorkspaceState()
{
    QSettings settings(QStringLiteral("ShahidMustafa"), QStringLiteral("MarcSLM"));
    if (settings.contains(QStringLiteral("window/geometry"))) {
        restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    }
    if (settings.contains(QStringLiteral("window/state"))) {
        restoreState(settings.value(QStringLiteral("window/state")).toByteArray());
    }
}

void MainWindow::saveWorkspaceState()
{
    QSettings settings(QStringLiteral("ShahidMustafa"), QStringLiteral("MarcSLM"));
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/state"), saveState());
}

// ============================================================================
// Sidebar & Status Helpers
// ============================================================================

void MainWindow::updateSidebarStatistics()
{
    if (m_modelCountLabel && m_scene) {
        m_modelCountLabel->setText(
            QString("%1 (%2 vis)").arg(m_scene->partCount()).arg(m_scene->visiblePartCount()));
    }
    if (m_configStatusLabel) {
        if (m_hasLoadedConfig) {
            const QFileInfo fi(QString::fromStdWString(buildConfigFilePath.wstring()));
            m_configStatusLabel->setText(
                QString("%1 (%2, %3mm)")
                    .arg(fi.fileName())
                    .arg(QString::fromStdString(m_buildConfigSummary.supportType))
                    .arg(m_buildConfigSummary.layerThicknessMm, 0, 'f', 2));
            m_configStatusLabel->setStyleSheet(
                "QLabel { color: #27AE60; font-weight: 600; font-size: 11px; padding: 2px; }");
        } else {
            m_configStatusLabel->setText(tr("Not Set"));
            m_configStatusLabel->setStyleSheet(
                "QLabel { color: #E74C3C; font-weight: 600; font-size: 11px; padding: 2px; }");
        }
    }
    if (m_dllAbiStatusLabel && m_apiService) {
        const auto caps = m_apiService->ensureLoaded();
        if (!caps.dllLoaded) {
            m_dllAbiStatusLabel->setText(tr("V2 DLL Required"));
            m_dllAbiStatusLabel->setToolTip(caps.loadError);
            m_dllAbiStatusLabel->setStyleSheet(
                "QLabel { color: #E74C3C; font-weight: 600; font-size: 11px; padding: 2px; }");
        } else {
            const unsigned int maj = (caps.abiVersion >> 16) & 0xFFFFu;
            const unsigned int min = caps.abiVersion & 0xFFFFu;
            m_dllAbiStatusLabel->setText(QString("ABI v%1.%2 (Strict V2)").arg(maj).arg(min));
            m_dllAbiStatusLabel->setToolTip(caps.dllPath);
            m_dllAbiStatusLabel->setStyleSheet(
                "QLabel { color: #27AE60; font-weight: 600; font-size: 11px; padding: 2px; }");
        }
    }
    if (m_ribbon && m_scene) {
        bool anySupports = false;
        for (const auto *part : m_scene->allPartsOrdered()) {
            if (part && part->support.mesh) { anySupports = true; break; }
        }
        m_ribbon->updateSceneContext(m_scene->partCount(), m_scene->selectedPartIds().size(), anySupports);
        m_ribbon->setPlacementModeValue(m_placementMode);
    }
}

void MainWindow::updateProgressDisplay(const QString& message, int percent)
{
    if (progressBar) {
        progressBar->setVisible(true);
        if (percent >= 0 && percent <= 100) {
            progressBar->setRange(0, 100);
            progressBar->setValue(percent);
            progressBar->setFormat(message.isEmpty() ? QString("%p%")
                                                     : QString("%1 (%p%)").arg(message));
        } else {
            progressBar->setRange(0, 0); // Indeterminate
            progressBar->setFormat(message);
        }
    }
    if (!message.isEmpty()) {
        statusBar()->showMessage(message);
    }
}

void MainWindow::onToggleSidebarClicked()
{
    animateSidebarToggle();
}

void MainWindow::animateSidebarToggle()
{
    if (!leftSidebar || !btnSettings) {
        return;
    }

    const int startWidth = isSidebarCollapsed ? 50 : 290;
    const int endWidth = isSidebarCollapsed ? 290 : 50;

    auto *widthAnimation = new QPropertyAnimation(leftSidebar, "minimumWidth", this);
    widthAnimation->setDuration(300);
    widthAnimation->setStartValue(startWidth);
    widthAnimation->setEndValue(endWidth);
    widthAnimation->setEasingCurve(QEasingCurve::InOutQuad);

    auto *opacityEffect = new QGraphicsOpacityEffect(leftSidebar);
    leftSidebar->setGraphicsEffect(opacityEffect);
    auto *opacityAnimation = new QPropertyAnimation(opacityEffect, "opacity", this);
    opacityAnimation->setDuration(300);
    opacityAnimation->setStartValue(isSidebarCollapsed ? 0.5 : 1.0);
    opacityAnimation->setEndValue(isSidebarCollapsed ? 1.0 : 0.5);

    widthAnimation->start(QAbstractAnimation::DeleteWhenStopped);
    opacityAnimation->start(QAbstractAnimation::DeleteWhenStopped);

    isSidebarCollapsed = !isSidebarCollapsed;
    btnSettings->setText(isSidebarCollapsed ? QStringLiteral("Cfg") : QStringLiteral("Settings"));
}

void MainWindow::activateButton(QPushButton *button)
{
    if (!button) {
        return;
    }
    if (currentActiveButton) {
        currentActiveButton->setStyleSheet(
            "text-align: left; padding: 10px; font-size: 14px; "
            "background-color: transparent; color: white; border: none;"
        );
    }
    button->setStyleSheet(
        "text-align: left; padding: 10px; font-size: 14px; "
        "background-color: #4C566A; color: white; border: none;"
    );
    currentActiveButton = button;
}

// ============================================================================
// Button Click Handlers
// ============================================================================

void MainWindow::onAddConfigsButtonClicked()
{
    onLoadBuildConfigurationRequested();
}

void MainWindow::onShowHatchesButtonClicked()
{
    onLayerViewerRequested();
}

void MainWindow::onGenerateSupportsButtonClicked()
{
    if (!m_supportController || !m_sliceThread.isNull()) {
        return;
    }
    if (!ensureActiveGlobalConfigOnDisk()) {
        return;
    }
    // Always regenerate supports cleanly for all visible parts on the build plate
    // (use right-click -> 'Generate / Update Supports' in the model list for a single part).
    m_supportController->requestSupportPreview(-1, true);
}

void MainWindow::onSliceButtonClicked()
{
    if ((m_sliceThread && m_sliceThread->isRunning()) || (m_ribbon && m_supportController && m_supportController->isBusy())) {
        return;
    }

    // Cancel any in-flight support preview cleanly so slicing owns the DLL immediately
    if (m_supportController) {
        m_supportController->requestCancel();
    }
    if (m_scene) {
        m_scene->clearAllSupports();
    }

    if (textEdit) {
        textEdit->clear();
        textEdit->append("-Preparing models for slicing...");
    }

    m_sliceStagingDir = std::make_unique<QTemporaryDir>(
        QDir::tempPath() + QStringLiteral("/mslm-slice-XXXXXX"));
    if (!m_sliceStagingDir->isValid()) {
        appendLogMessage(tr("Unable to create a temporary directory for slicing."));
        m_sliceStagingDir.reset();
        return;
    }

    MarcSLM::Infrastructure::MarcJobRequest request;
    if (!buildSliceJobRequest(request)) {
        m_sliceStagingDir.reset();
        return;
    }

    logSliceJobPlacementSummary(request);

    if (m_ribbon) m_ribbon->updateJobBusyState(true, false);
    if (btnSlice) btnSlice->setEnabled(false);
    if (btnGenerateSupports) {
        btnGenerateSupports->setEnabled(false);
    }
    updateProgressDisplay(tr("Slicing models..."), -1);

    const std::vector<MarcSLM::Infrastructure::MarcJobModelSpec> requestModelsCopy = request.models;
    MarcSLM::Infrastructure::MarcApiService* api = m_apiService.get();
    QPointer<MainWindow> self(this);

    QThread *workerThread = QThread::create([self, api, req = std::move(request), requestModelsCopy]() {
        auto onProg = [self](const QString& msg, int pct) {
            if (!self) return;
            QMetaObject::invokeMethod(self.data(), [self, msg, pct]() {
                if (self) self->updateProgressDisplay(msg, pct);
            }, Qt::QueuedConnection);
        };
        auto onLog = [self](const QString& line) {
            if (!self) return;
            QMetaObject::invokeMethod(self.data(), [self, line]() {
                if (self) self->appendLogMessage(line);
            }, Qt::QueuedConnection);
        };

        MarcSLM::Infrastructure::MarcJobOutcome outcome = api->runSliceJob(req, onProg, onLog);

        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, outcome = std::move(outcome), requestModelsCopy]() {
            if (!self) return;
            if (!outcome.supportOutputs.empty() && self->m_supportController) {
                self->m_supportController->applySupportOutputs(outcome.supportOutputs, requestModelsCopy);
            }
            if (outcome.succeeded) {
                self->statusBar()->showMessage(tr("Slicing and export completed."), 8000);
                if (self->m_layerPreviewWindow) {
                    const double lt = self->m_scene ? self->m_scene->globalConfig().getDouble("layer_thickness") : 0.2;
                    const double pr = self->m_scene ? self->m_scene->plateRadius() : 100.0;
                    self->m_layerPreviewWindow->syncWithSlicerContext(
                        QCoreApplication::applicationDirPath() + QStringLiteral("/OutPut"), lt, pr, true);
                }
            } else if (outcome.cancelled) {
                self->statusBar()->showMessage(tr("Slicing cancelled."), 5000);
            } else {
                self->statusBar()->showMessage(tr("Slicing failed: %1").arg(outcome.errorMessage), 8000);
            }
            if (!outcome.succeeded) {
                self->updateProgressDisplay(outcome.cancelled ? tr("Slicing cancelled") : tr("Slicing failed"), 100);
            } else {
                self->updateProgressDisplay(tr("Slice complete"), 100);
            }
        }, Qt::QueuedConnection);
    });
    m_sliceThread = workerThread;

    connect(workerThread, &QThread::finished, this, [this, workerThread]() {
        if (btnSlice) {
            btnSlice->setEnabled(true);
        }
        if (btnGenerateSupports) {
            btnGenerateSupports->setEnabled(m_supportController ? !m_supportController->isBusy() : true);
        }
        if (progressBar) {
            progressBar->setVisible(false);
        }
        m_sliceStagingDir.reset();
        if (m_sliceThread == workerThread) {
            m_sliceThread.clear();
        }
        if (m_ribbon) m_ribbon->updateJobBusyState(false, m_supportController && m_supportController->isBusy());
        workerThread->deleteLater();
    });

    workerThread->start();
}

void MainWindow::onSettingsButtonClicked()
{
    if (!m_globalSettingsDialog) {
        m_globalSettingsDialog = new MarcSLM::Presentation::GlobalSettingsDialog(this);
        connect(m_globalSettingsDialog,
                &MarcSLM::Presentation::GlobalSettingsDialog::globalConfigApplied,
                this,
                &MainWindow::applyAndActivateGlobalConfig);
    }

    const MarcSLM::Config::BuildConfig activeCfg = m_scene ? m_scene->globalConfig()
                                                           : MarcSLM::Config::BuildConfig{};
    const QString activeCfgPath = buildConfigFilePath.empty()
                                      ? QString()
                                      : QString::fromStdWString(buildConfigFilePath.wstring());
    const QString stlDir = m_scene ? m_scene->activeModelDirectory() : QString();
    m_globalSettingsDialog->openWithContext(activeCfg, activeCfgPath, stlDir);
}

void MainWindow::openPartParametersDialog(const QList<int>& partIds)
{
    if (!m_scene || partIds.isEmpty()) {
        return;
    }
    if (!m_partConfigDialog) {
        m_partConfigDialog = new MarcSLM::Presentation::PartConfigDialog(m_scene, m_undoStack, this);
    }
    m_partConfigDialog->openForParts(partIds);
}

void MainWindow::applyAndActivateGlobalConfig(const QString& configFilePath,
                                              const MarcSLM::Config::BuildConfig& config)
{
    if (configFilePath.isEmpty()) {
        return;
    }
    buildConfigFilePath = std::filesystem::path(configFilePath.toStdWString());
    buildStylesFilePath = buildConfigFilePath;
    m_buildConfigSummary = config.toSummary();
    m_hasLoadedConfig = true;

    if (m_scene) {
        m_scene->setGlobalConfig(config);
    }
    if (m_supportController) {
        m_supportController->setConfiguration(configFilePath, configFilePath, m_buildConfigSummary);
    }

    updateSidebarStatistics();
    appendLogMessage(
        tr("-Activated Global Config '%1': layer=%2 mm, scan=%3, 3D supports=%4 (%5)")
            .arg(QFileInfo(configFilePath).fileName())
            .arg(m_buildConfigSummary.layerThicknessMm, 0, 'f', 3)
            .arg(QString::fromStdString(config.getString("scan_strategy", "checkerboard")))
            .arg(m_buildConfigSummary.support3dMeshEnabled ? "ON" : "OFF")
            .arg(QString::fromStdString(m_buildConfigSummary.supportType)));
}

bool MainWindow::ensureActiveGlobalConfigOnDisk()
{
    if (!buildConfigFilePath.empty() && std::filesystem::exists(buildConfigFilePath)) {
        return true;
    }

    // Save/load config directly in the directory from where STL models were picked
    const QString stlDir = m_scene ? m_scene->activeModelDirectory() : QString();
    if (!stlDir.isEmpty() && QDir(stlDir).exists()) {
        const QString autoCfgPath = QDir(stlDir).filePath(QStringLiteral("marc_build_config.json"));
        if (QFileInfo::exists(autoCfgPath)) {
            MarcSLM::Config::BuildConfig existing;
            QString readErr;
            if (MarcSLM::Infrastructure::JsoncConfigReader::readFullBuildConfig(autoCfgPath, existing, readErr)) {
                applyAndActivateGlobalConfig(autoCfgPath, existing);
                return true;
            }
        } else {
            const MarcSLM::Config::BuildConfig defaults = m_scene ? m_scene->globalConfig()
                                                                  : MarcSLM::Config::BuildConfig{};
            QString writeErr;
            if (MarcSLM::Infrastructure::JsoncConfigReader::writeBuildConfigJsonc(
                    autoCfgPath,
                    defaults,
                    QStringLiteral("MarcSLM Master Global DMLS Build Configuration"),
                    nullptr,
                    writeErr)) {
                applyAndActivateGlobalConfig(autoCfgPath, defaults);
                return true;
            }
        }
    }

    QMessageBox::warning(this, tr("Configuration Required"),
                         tr("Please import an STL model first or select/apply a configuration via 'Settings' / 'Add Config JSON'."));
    return false;
}

// ============================================================================
// File Operations and Dialog Handlers
// ============================================================================

void MainWindow::onLoadSTLModelsRequested()
{
    const QString startDir = m_scene ? m_scene->activeModelDirectory() : QString();
    const QStringList fileNames = QFileDialog::getOpenFileNames(
        this,
        tr("Open STL Models"),
        startDir,
        tr("STL Files (*.stl);;All Files (*)")
    );

    if (fileNames.isEmpty()) {
        appendLogMessage("-No STL models selected.");
        return;
    }

    for (const QString &fileName : fileNames) {
        appendLogMessage("-Selected STL Model: " + QFileInfo(fileName).fileName());
    }
    appendLogMessage("-Number of STL Models: " + QString::number(fileNames.size()));
    importModelFiles(fileNames);
}

void MainWindow::onLoadBuildConfigurationRequested()
{
    const QString startDir = m_scene ? m_scene->activeModelDirectory() : QString();
    const QString fileName = QFileDialog::getOpenFileName(
        this,
        tr("Select Build Config JSON"),
        startDir,
        tr("JSON / JSONC Files (*.json);;All Files (*)")
    );

    if (fileName.isEmpty()) {
        appendLogMessage("-No JSON configuration file selected.");
        return;
    }

    MarcSLM::Config::BuildConfig fullConfig;
    QString parseErr;
    if (!MarcSLM::Infrastructure::JsoncConfigReader::readFullBuildConfig(fileName, fullConfig, parseErr)) {
        QMessageBox::warning(this, tr("Invalid Configuration JSON"), parseErr);
        appendLogMessage(QString("-Config JSON error: %1").arg(parseErr));
        return;
    }

    applyAndActivateGlobalConfig(fileName, fullConfig);
}

void MainWindow::onLoadBuildStyleRequested()
{
    const QString fileName = QFileDialog::getOpenFileName(
        this,
        tr("Select Build Style JSON"),
        "",
        tr("JSON Files (*.json);;All Files (*)")
    );

    if (fileName.isEmpty()) {
        appendLogMessage("-No JSON configuration file selected.");
        return;
    }

    appendLogMessage("-Selected Styles File: " + QFileInfo(fileName).fileName());
    buildStylesFilePath = std::filesystem::path(fileName.toStdWString());
}

void MainWindow::onLayerViewerRequested()
{
    if (!m_layerPreviewWindow) {
        m_layerPreviewWindow = new MarcSLM::Presentation::LayerPreviewWindow(this);
        m_layerPreviewWindow->setAttribute(Qt::WA_DeleteOnClose);
    }

    const double layerThicknessMm = m_scene ? m_scene->globalConfig().getDouble("layer_thickness") : 0.20;
    const double plateRadiusMm = m_scene ? m_scene->plateRadius() : 100.0;
    const QString outSearchRoot = QCoreApplication::applicationDirPath() + QStringLiteral("/OutPut");

    m_layerPreviewWindow->syncWithSlicerContext(outSearchRoot, layerThicknessMm, plateRadiusMm, true);
    m_layerPreviewWindow->show();
    if (m_layerPreviewWindow->isMinimized()) {
        m_layerPreviewWindow->showNormal();
    }
    m_layerPreviewWindow->raise();
    m_layerPreviewWindow->activateWindow();
}

// ============================================================================
// Model Import & DLL Slice Job Construction
// ============================================================================

void MainWindow::importModelFiles(const QStringList& paths)
{
    if (!m_scene || !m_undoStack || paths.isEmpty()) {
        return;
    }

    const QString firstModelDir = QFileInfo(paths.front()).absolutePath();
    m_scene->setLastModelDirectory(firstModelDir);

    m_undoStack->beginMacro(tr("Import Models"));
    int imported = 0;
    for (const QString& path : paths) {
        MarcSLM::Scene::PartSnapshot snapshot;
        QString error;
        if (!m_scene->loadMeshFile(path, snapshot, error)) {
            appendLogMessage(tr("Import failed: %1").arg(error));
            continue;
        }
        m_undoStack->push(new MarcSLM::Presentation::AddPartsCommand(
            m_scene, std::vector<MarcSLM::Scene::PartSnapshot>{std::move(snapshot)}));
        ++imported;
    }
    m_undoStack->endMacro();
    if (imported > 0) {
        if (m_viewport) {
            m_viewport->fitAll();
        }
        // Automatically guide config directory to the STL model folder:
        // If marc_build_config.json already exists in this folder and no config is active yet, load it.
        if (!m_hasLoadedConfig && !firstModelDir.isEmpty()) {
            const QString siblingCfg = QDir(firstModelDir).filePath(QStringLiteral("marc_build_config.json"));
            if (QFileInfo::exists(siblingCfg)) {
                MarcSLM::Config::BuildConfig loaded;
                QString err;
                if (MarcSLM::Infrastructure::JsoncConfigReader::readFullBuildConfig(siblingCfg, loaded, err)) {
                    applyAndActivateGlobalConfig(siblingCfg, loaded);
                }
            }
        }
    }
    updateSidebarStatistics();
}

bool MainWindow::buildSliceJobRequest(MarcSLM::Infrastructure::MarcJobRequest& outRequest)
{
    if (!ensureActiveGlobalConfigOnDisk()) {
        return false;
    }
    if (buildStylesFilePath.empty() || !std::filesystem::exists(buildStylesFilePath)) {
        buildStylesFilePath = buildConfigFilePath;
    }
    if (!m_scene || !m_sliceStagingDir || !m_sliceStagingDir->isValid() || !m_apiService) {
        appendLogMessage(tr("-Scene or temporary staging directory is unavailable."));
        return false;
    }

    if (m_scene->warningPartCount() > 0) {
        const auto choice = QMessageBox::question(
            this,
            tr("Build Volume Warning"),
            tr("%1.\n\nDo you still want to proceed with slicing?")
                .arg(m_scene->validationSummaryText()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (choice != QMessageBox::Yes) {
            return false;
        }
    }

    const auto caps = m_apiService->ensureLoaded();
    if (!caps.dllLoaded) {
        QMessageBox::critical(this, tr("Slicer DLL Unavailable"), caps.loadError);
        appendLogMessage(QString("-%1").arg(caps.loadError));
        return false;
    }

    const QString buildCfgQStr = QString::fromStdWString(buildConfigFilePath.wstring());
    const QString stylesCfgQStr = QString::fromStdWString(buildStylesFilePath.wstring());

    QString snapshotError;
    std::vector<MarcSLM::Infrastructure::MarcJobModelSpec> models =
        m_scene->createMarcJobSnapshot(
            buildCfgQStr,
            stylesCfgQStr,
            m_sliceStagingDir->path(),
            snapshotError);

    if (models.empty()) {
        const QString message = snapshotError.isEmpty()
                                    ? tr("No visible models are available to slice.")
                                    : snapshotError;
        QMessageBox::warning(this, tr("Model Preparation Failed"), message);
        return false;
    }

    outRequest = MarcSLM::Infrastructure::MarcJobRequest{};
    outRequest.bedWidthMm = static_cast<float>(m_scene->plateRadius() * 2.0);
    outRequest.bedDepthMm = static_cast<float>(m_scene->plateRadius() * 2.0);
    outRequest.spacingMm = static_cast<float>(m_buildConfigSummary.duplicateDistanceMm);
    outRequest.placementMode = m_placementMode;
    outRequest.configJsonPath = QDir::toNativeSeparators(buildCfgQStr);
    outRequest.stylesJsonPath = QDir::toNativeSeparators(stylesCfgQStr);
    outRequest.configSummary = m_buildConfigSummary;
    outRequest.models = std::move(models);
    return true;
}

void MainWindow::logSliceJobPlacementSummary(const MarcSLM::Infrastructure::MarcJobRequest& request)
{
    appendLogMessage(tr("-Prepared %1 visible model(s) on %2 x %3 mm plate (%4):")
                         .arg(request.models.size())
                         .arg(request.bedWidthMm, 0, 'f', 1)
                         .arg(request.bedDepthMm, 0, 'f', 1)
                         .arg(request.placementMode == MARC_PLACEMENT_GUI_EXPLICIT_XYZ
                                  ? "GUI Explicit XYZ"
                                  : "DLL Auto-Arrange"));

    qDebug() << "======== MarcJobRequest Models ========";
    for (const auto& m : request.models) {
        const auto& p = m.explicitPlacement;
        const QString cfgTag = m.hasPerPartConfig
                                   ? QString("Per-Part '%1'").arg(QFileInfo(m.buildConfigPath).fileName())
                                   : QStringLiteral("Global");
        const QString line = QString("  [ID #%1 '%2'] XYZ=(%3, %4, %5) mm | RPY=(%6, %7, %8) deg | Cfg=%9")
                                 .arg(m.partId)
                                 .arg(m.partName)
                                 .arg(p.xpos, 0, 'f', 2)
                                 .arg(p.ypos, 0, 'f', 2)
                                 .arg(p.zpos, 0, 'f', 2)
                                 .arg(MarcSLM::Scene::TransformMath::radToDeg(p.rollRad), 0, 'f', 1)
                                 .arg(MarcSLM::Scene::TransformMath::radToDeg(p.pitchRad), 0, 'f', 1)
                                 .arg(MarcSLM::Scene::TransformMath::radToDeg(p.yawRad), 0, 'f', 1)
                                 .arg(cfgTag);
        appendLogMessage(line);
        qDebug().noquote() << line << "STL:" << m.effectiveStlPath << "CfgPath:" << m.buildConfigPath;
    }
    qDebug() << "=======================================";
}

void MainWindow::appendLogMessage(const QString &message)
{
    if (textEdit) {
        textEdit->append(message);
    }
}

void MainWindow::orientationOptimization()
{
}
