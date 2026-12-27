#include "mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QKeySequence>
#include <QMetaObject>
#include <QSettings>
#include <QStatusBar>
#include <QThread>
#include <QUrl>

#include <array>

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
    setupUserInterface();
    updateSidebarStatistics();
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

void MainWindow::setupUserInterface()
{
    // 1. Full-width Industrial Top Ribbon mounted above all QDockWidgets
    m_ribbon = new MarcSLM::Presentation::IndustrialRibbonBar(this);
    setMenuWidget(m_ribbon);

    // 2. Dominating Central 3D Build-Plate Viewport
    m_viewport = new MarcSLM::Infrastructure::BuildPlateViewport(m_scene, m_undoStack, this);
    m_viewport->setObjectName(QStringLiteral("buildPlateViewport"));
    setCentralWidget(m_viewport);

    // Give Left & Right docks full vertical height while Bottom Operation Log sits beneath the 3D viewport
    setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);

    // 3. Left Dock: Build Plate Objects
    m_modelsDock = new QDockWidget(tr("Build Plate Objects"), this);
    m_modelsDock->setObjectName(QStringLiteral("modelsDock"));
    m_modelsDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_objectList = new MarcSLM::Presentation::SceneObjectListWidget(m_scene, m_undoStack, m_modelsDock);
    m_objectList->setMinimumWidth(250);
    m_modelsDock->setWidget(m_objectList);
    addDockWidget(Qt::LeftDockWidgetArea, m_modelsDock);

    // 4. Right Dock: XYZ & Orientation Inspector
    m_inspectorDock = new QDockWidget(tr("XYZ & Orientation Inspector"), this);
    m_inspectorDock->setObjectName(QStringLiteral("inspectorDock"));
    m_inspectorDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_transformInspector = new MarcSLM::Presentation::TransformInspectorWidget(m_scene, m_undoStack, m_inspectorDock);
    m_transformInspector->setMinimumWidth(290);
    m_inspectorDock->setWidget(m_transformInspector);
    addDockWidget(Qt::RightDockWidgetArea, m_inspectorDock);

    // 5. Bottom Dock: Operation Log Console
    m_logDock = new QDockWidget(tr("Operation Log"), this);
    m_logDock->setObjectName(QStringLiteral("logDock"));
    m_logDock->setAllowedAreas(Qt::BottomDockWidgetArea | Qt::TopDockWidgetArea);
    textEdit = new QTextEdit(m_logDock);
    textEdit->setObjectName(QStringLiteral("consoleLogEdit"));
    textEdit->setReadOnly(true);
    textEdit->setMaximumHeight(220);
    textEdit->append(QStringLiteral("<span style='color: #34D399;'>[OK]</span> "
                                    "<span style='color: #7DD3FC;'>MarcSLM Industrial Console Ready</span>"));
    m_logDock->setWidget(textEdit);
    addDockWidget(Qt::BottomDockWidgetArea, m_logDock);
    resizeDocks({m_logDock}, {125}, Qt::Vertical);

    // 6. Sleek Bottom Status Bar with Telemetry Badges & Inline Glossy Progress Bar
    auto *status = statusBar();
    m_sceneStatusLabel = new QLabel(m_scene->validationSummaryText(), status);
    m_sceneStatusLabel->setObjectName(QStringLiteral("statusPill"));

    m_configStatusLabel = new QLabel(tr("Config: Not Set"), status);
    m_configStatusLabel->setObjectName(QStringLiteral("statusPill"));

    m_dllAbiStatusLabel = new QLabel(tr("ABI: checking"), status);
    m_dllAbiStatusLabel->setObjectName(QStringLiteral("statusPill"));

    m_modelCountLabel = new QLabel(tr("Models: 0"), status);
    m_modelCountLabel->setObjectName(QStringLiteral("statusPill"));

    progressBar = new QProgressBar(status);
    progressBar->setObjectName(QStringLiteral("statusProgress"));
    progressBar->setMinimumWidth(210);
    progressBar->setMaximumWidth(280);
    progressBar->setFixedHeight(18);
    progressBar->setRange(0, 100);
    progressBar->setVisible(false);

    m_coordLabel = new QLabel(QStringLiteral("X 0.00  Y 0.00  Z 0.00"), status);
    m_coordLabel->setObjectName(QStringLiteral("statusCoordPill"));

    status->addPermanentWidget(m_sceneStatusLabel);
    status->addPermanentWidget(m_configStatusLabel);
    status->addPermanentWidget(m_dllAbiStatusLabel);
    status->addPermanentWidget(m_modelCountLabel);
    status->addPermanentWidget(progressBar);
    status->addPermanentWidget(m_coordLabel);

    connectSignalsAndSlots();
    applyApplicationTheme();

    setWindowTitle(tr("MarcSLM — DMLS / LPBF Build Processor"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/icon3.png")));
    status->showMessage(tr("Ready  |  Q Select  T Move  R Rotate  F Lay Flat  |  Ctrl+G Supports  |  Ctrl+B Slice"));

    resize(1460, 900);
    setMinimumSize(1024, 680);
}

void MainWindow::connectSignalsAndSlots()
{
    // ---- 1. Viewport 3D Gizmo, Lay-Flat, Drag-Drop & Coordinate Callbacks ----
    if (m_viewport) {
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
        connect(m_viewport, &MarcSLM::Infrastructure::BuildPlateViewport::gizmoModeChanged,
                this, [this](MarcSLM::Infrastructure::GizmoMode mode) {
                    if (m_ribbon) m_ribbon->setActiveGizmoMode(mode);
                });
        connect(m_viewport, &MarcSLM::Infrastructure::BuildPlateViewport::worldCoordinateChanged,
                this, [this](double x, double y, double z) {
                    if (m_coordLabel) {
                        m_coordLabel->setText(QStringLiteral("X %1  Y %2  Z %3")
                                                  .arg(x, 0, 'f', 2)
                                                  .arg(y, 0, 'f', 2)
                                                  .arg(z, 0, 'f', 2));
                    }
                });
    }

    // ---- 2. Left Dock (SceneObjectListWidget) & Right Dock (TransformInspectorWidget) ----
    if (m_objectList) {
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
                    if (m_supportController && ensureActiveGlobalConfigOnDisk()) {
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
    }

    if (m_transformInspector) {
        connect(m_transformInspector, &MarcSLM::Presentation::TransformInspectorWidget::editPartParametersRequested,
                this, &MainWindow::openPartParametersDialog);
    }

    // ---- 3. Industrial Top Ribbon 1-to-1 Command Connections ----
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
                                                  .arg(m_scene->partCount())) != QMessageBox::Yes) {
                        return;
                    }
                    QList<int> ids;
                    for (const auto *part : m_scene->allPartsOrdered()) {
                        if (part) ids.append(part->id);
                    }
                    m_undoStack->push(new MarcSLM::Presentation::RemovePartsCommand(m_scene, ids));
                });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::openGlobalSettingsRequested,
                this, &MainWindow::onSettingsButtonClicked);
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
                this, [this](bool visible) {
                    if (m_viewport) m_viewport->setGlobalSupportsVisible(visible);
                });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::supportDisplayStyleChanged,
                this, [this](MarcSLM::Infrastructure::SupportDisplayStyle style) {
                    if (m_viewport) m_viewport->setSupportDisplayStyle(style);
                });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::supportOpacityChanged,
                this, [this](double opacity) {
                    if (m_viewport) m_viewport->setSupportOpacity(opacity);
                });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::placementModeChanged,
                this, [this](MarcPlacementMode mode) {
                    m_placementMode = mode;
                    if (m_supportController) {
                        m_supportController->setPlacementMode(mode);
                    }
                    appendLogMessage(m_placementMode == MARC_PLACEMENT_GUI_EXPLICIT_XYZ
                                         ? tr("-Placement mode set to GUI Explicit XYZ (authoritative user coordinates).")
                                         : tr("-Placement mode set to DLL Auto-Arrange."));
                });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::gizmoModeSelected,
                this, [this](MarcSLM::Infrastructure::GizmoMode mode) {
                    if (m_viewport) m_viewport->setMode(mode);
                });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::fitAllRequested,
                this, [this]() { if (m_viewport) m_viewport->fitAll(); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::focusSelectedRequested,
                this, [this]() {
                    if (m_viewport && m_scene && !m_scene->selectedPartIds().isEmpty()) {
                        m_viewport->focusPart(m_scene->selectedPartIds().back());
                    }
                });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::cameraPresetRequested,
                this, [this](MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset preset) {
                    if (m_viewport) m_viewport->setCameraPreset(preset);
                });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::clearLogRequested,
                this, [this]() { if (textEdit) textEdit->clear(); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::toggleThemeRequested,
                this, []() { MarcSLM::Presentation::ThemeManager::instance().toggleTheme(); });
        connect(m_ribbon, &MarcSLM::Presentation::IndustrialRibbonBar::clearAllSupportsRequested,
                this, [this]() {
                    if (m_scene) {
                        m_scene->clearAllSupports();
                        appendLogMessage(tr("-Cleared all 3D support meshes from viewport."));
                    }
                });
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
                this, [this]() {
                    if (m_scene && !m_scene->selectedPartIds().isEmpty()) {
                        openPartParametersDialog(m_scene->selectedPartIds());
                    }
                });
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
                    appendLogMessage(tr("-Cancellation requested for active operation."));
                });

        m_ribbon->bindDockViewActions(m_modelsDock->toggleViewAction(),
                                      m_inspectorDock->toggleViewAction(),
                                      m_logDock->toggleViewAction());
    }

    // ---- 4. Single Authoritative Undo / Redo Registration ----
    if (m_undoStack) {
        QAction *undoAction = m_undoStack->createUndoAction(this, tr("Undo"));
        undoAction->setShortcut(QKeySequence::Undo);
        addAction(undoAction);

        QAction *redoAction = m_undoStack->createRedoAction(this, tr("Redo"));
        redoAction->setShortcut(QKeySequence::Redo);
        addAction(redoAction);

        if (m_ribbon) {
            m_ribbon->bindUndoRedoActions(undoAction, redoAction);
        }
    }

    // ---- 5. SupportPreviewController & BuildPlateScene Telemetry Signals ----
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
                    if (progressBar && !busy && m_sliceThread.isNull()) {
                        progressBar->setVisible(false);
                    }
                });
        connect(m_supportController, &MarcSLM::Infrastructure::SupportPreviewController::previewFinished,
                this, [this](bool ok, const QString& summary) {
                    statusBar()->showMessage(summary, 6000);
                    if (!ok && m_sliceThread.isNull() && progressBar) {
                        progressBar->setVisible(false);
                    }
                });
    }

    if (m_scene) {
        connect(m_scene, &MarcSLM::Scene::BuildPlateScene::partAdded, this, [this](int) { updateSidebarStatistics(); });
        connect(m_scene, &MarcSLM::Scene::BuildPlateScene::partRemoved, this, [this](int) { updateSidebarStatistics(); });
        connect(m_scene, &MarcSLM::Scene::BuildPlateScene::sceneCleared, this, &MainWindow::updateSidebarStatistics);
        connect(m_scene, &MarcSLM::Scene::BuildPlateScene::selectionChanged, this,
                [this](const QList<int>&) { updateSidebarStatistics(); });
        connect(m_scene, &MarcSLM::Scene::BuildPlateScene::partSupportChanged, this,
                [this](int) { updateSidebarStatistics(); });
        connect(m_scene, &MarcSLM::Scene::BuildPlateScene::validationChanged, this, [this]() {
            if (m_sceneStatusLabel) m_sceneStatusLabel->setText(m_scene->validationSummaryText());
            updateSidebarStatistics();
        });
    }

    // ---- 6. Global Window Keyboard Shortcuts ----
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
    addShortcut(QKeySequence(QStringLiteral("Ctrl+,")), tr("Global Settings"), [this]() { onSettingsButtonClicked(0); });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+A")), tr("Select All"), [this]() { if (m_scene) m_scene->selectAll(); });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+F1")), tr("Collapse Ribbon"), [this]() {
        if (m_ribbon) m_ribbon->setRibbonCollapsed(!m_ribbon->isRibbonCollapsed());
    });
    addShortcut(QKeySequence(QStringLiteral("Q")), tr("Select Mode"), [this]() {
        if (m_viewport) m_viewport->setMode(MarcSLM::Infrastructure::GizmoMode::Select);
    });
    addShortcut(QKeySequence(QStringLiteral("T")), tr("Translate Mode"), [this]() {
        if (m_viewport) m_viewport->setMode(MarcSLM::Infrastructure::GizmoMode::Translate);
    });
    addShortcut(QKeySequence(QStringLiteral("R")), tr("Rotate Mode"), [this]() {
        if (m_viewport) m_viewport->setMode(MarcSLM::Infrastructure::GizmoMode::Rotate);
    });
    addShortcut(QKeySequence(QStringLiteral("F")), tr("Lay Flat Mode"), [this]() {
        if (m_viewport) m_viewport->setMode(MarcSLM::Infrastructure::GizmoMode::LayFlat);
    });
    addShortcut(QKeySequence(QStringLiteral("Z")), tr("Focus Selected Part"), [this]() {
        if (m_viewport && m_scene && !m_scene->selectedPartIds().isEmpty()) {
            m_viewport->focusPart(m_scene->selectedPartIds().back());
        }
    });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+G")), tr("Generate Supports"), [this]() {
        onGenerateSupportsButtonClicked();
    });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+P")), tr("Edit Selected Part Parameters"), [this]() {
        if (m_scene && !m_scene->selectedPartIds().isEmpty()) {
            openPartParametersDialog(m_scene->selectedPartIds());
        }
    });

    const std::array<std::pair<QString, MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset>, 6> cameras = {{
        {QStringLiteral("0"), MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Isometric},
        {QStringLiteral("1"), MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Top},
        {QStringLiteral("2"), MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Front},
        {QStringLiteral("3"), MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Back},
        {QStringLiteral("4"), MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Left},
        {QStringLiteral("5"), MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset::Right}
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

void MainWindow::applyApplicationTheme()
{
    auto &theme = MarcSLM::Presentation::ThemeManager::instance();
    theme.applySavedTheme();
    connect(&theme, &MarcSLM::Presentation::ThemeManager::themeChanged,
            this, [this](MarcSLM::Presentation::AppTheme selected) {
                const bool dark = (selected == MarcSLM::Presentation::AppTheme::MidnightDark);
                if (m_viewport) m_viewport->applyVisualTheme(dark);
                if (m_ribbon) m_ribbon->refreshThemeIndicators(dark);
                updateSidebarStatistics();
            });
    if (m_viewport) m_viewport->applyVisualTheme(theme.isDark());
    if (m_ribbon) m_ribbon->refreshThemeIndicators(theme.isDark());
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
    if (m_ribbon) {
        m_ribbon->bindDockViewActions(m_modelsDock->toggleViewAction(),
                                      m_inspectorDock->toggleViewAction(),
                                      m_logDock->toggleViewAction());
    }
}

void MainWindow::saveWorkspaceState()
{
    QSettings settings(QStringLiteral("ShahidMustafa"), QStringLiteral("MarcSLM"));
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/state"), saveState());
}

// ============================================================================
// Status & Telemetry Helpers
// ============================================================================

void MainWindow::updateSidebarStatistics()
{
    const bool dark = MarcSLM::Presentation::ThemeManager::instance().isDark();
    const QString okColor  = dark ? QStringLiteral("#34D399") : QStringLiteral("#059669");
    const QString errColor = dark ? QStringLiteral("#F87171") : QStringLiteral("#DC2626");

    if (m_sceneStatusLabel && m_scene) {
        m_sceneStatusLabel->setText(m_scene->validationSummaryText());
        m_sceneStatusLabel->setStyleSheet(
            m_scene->warningPartCount() > 0
                ? QString("QLabel#statusPill { color: %1; }").arg(errColor)
                : QString());
    }
    if (m_modelCountLabel && m_scene) {
        m_modelCountLabel->setText(
            tr("Models: %1 (%2 vis)").arg(m_scene->partCount()).arg(m_scene->visiblePartCount()));
    }
    if (m_configStatusLabel) {
        if (m_hasLoadedConfig) {
            const QFileInfo fi(QString::fromStdWString(buildConfigFilePath.wstring()));
            const QString alloy = m_scene
                                      ? QString::fromStdString(m_scene->globalConfig().getString("material_id", "Ti6Al4V"))
                                      : QStringLiteral("Ti6Al4V");
            m_configStatusLabel->setText(
                QString("%1 | %2 | %3mm")
                    .arg(fi.fileName(), alloy)
                    .arg(m_buildConfigSummary.layerThicknessMm, 0, 'f', 2));
            m_configStatusLabel->setStyleSheet(QString("QLabel#statusPill { color: %1; }").arg(okColor));
        } else {
            m_configStatusLabel->setText(tr("Config: Auto (On Slice/Import)"));
            m_configStatusLabel->setStyleSheet(QString());
        }
    }
    if (m_dllAbiStatusLabel && m_apiService) {
        const auto caps = m_apiService->ensureLoaded();
        if (!caps.dllLoaded) {
            m_dllAbiStatusLabel->setText(tr("V2 DLL Required"));
            m_dllAbiStatusLabel->setToolTip(caps.loadError);
            m_dllAbiStatusLabel->setStyleSheet(QString("QLabel#statusPill { color: %1; }").arg(errColor));
        } else {
            const unsigned int maj = (caps.abiVersion >> 16) & 0xFFFFu;
            const unsigned int min = caps.abiVersion & 0xFFFFu;
            m_dllAbiStatusLabel->setText(QString("DLL ABI v%1.%2").arg(maj).arg(min));
            m_dllAbiStatusLabel->setToolTip(caps.dllPath);
            m_dllAbiStatusLabel->setStyleSheet(QString("QLabel#statusPill { color: %1; }").arg(okColor));
        }
    }
    if (m_ribbon && m_scene) {
        bool anySupports = false;
        for (const auto *part : m_scene->allPartsOrdered()) {
            if (part && part->support.mesh) {
                anySupports = true;
                break;
            }
        }
        m_ribbon->updateSceneContext(m_scene->partCount(),
                                     static_cast<int>(m_scene->selectedPartIds().size()),
                                     anySupports);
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
            progressBar->setFormat(message.isEmpty() ? QStringLiteral("%p%")
                                                     : QStringLiteral("%1 (%p%)").arg(message));
        } else {
            progressBar->setRange(0, 0);
            progressBar->setFormat(message);
        }
    }
    if (!message.isEmpty()) {
        statusBar()->showMessage(message);
    }
}

// ============================================================================
// Button Click & Workflow Handlers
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
    m_supportController->requestSupportPreview(-1, true);
}

void MainWindow::onSliceButtonClicked()
{
    if (m_sliceThread && m_sliceThread->isRunning()) {
        return;
    }

    // Cancel and join any in-flight support preview cleanly so slicing owns the DLL exclusively
    if (m_supportController) {
        m_supportController->cancelAndWait();
    }
    if (m_scene) {
        m_scene->clearAllSupports();
    }

    if (textEdit) {
        textEdit->clear();
        textEdit->append(QStringLiteral("-Preparing models for slicing..."));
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
        }, Qt::QueuedConnection);
    });
    m_sliceThread = workerThread;

    connect(workerThread, &QThread::finished, this, [this, workerThread]() {
        if (progressBar) {
            progressBar->setVisible(false);
        }
        m_sliceStagingDir.reset();
        if (m_sliceThread == workerThread) {
            m_sliceThread.clear();
        }
        if (m_ribbon) {
            m_ribbon->updateJobBusyState(false, m_supportController && m_supportController->isBusy());
        }
        workerThread->deleteLater();
    });

    workerThread->start();
}

void MainWindow::onSettingsButtonClicked(int initialTabIndex)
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
    m_globalSettingsDialog->openWithContext(activeCfg, activeCfgPath, stlDir, initialTabIndex);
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
        tr("-Activated Global Config '%1': alloy=%2, layer=%3 mm, scan=%4, 3D supports=%5 (%6)")
            .arg(QFileInfo(configFilePath).fileName())
            .arg(QString::fromStdString(config.getString("material_id", "Ti6Al4V")))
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
                    QStringLiteral("MarcSLM Unified Master Global DMLS Build & Laser Styles Configuration (JSONC)"),
                    nullptr,
                    writeErr)) {
                applyAndActivateGlobalConfig(autoCfgPath, defaults);
                return true;
            }
        }
    }

    QMessageBox::warning(this, tr("Configuration Required"),
                         tr("Please import an STL model first or select/apply a configuration via 'Global Settings' / 'Load Config'."));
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
        appendLogMessage(QStringLiteral("-No STL models selected."));
        return;
    }

    for (const QString &fileName : fileNames) {
        appendLogMessage(QStringLiteral("-Selected STL Model: ") + QFileInfo(fileName).fileName());
    }
    appendLogMessage(QStringLiteral("-Number of STL Models: ") + QString::number(fileNames.size()));
    importModelFiles(fileNames);
}

void MainWindow::onLoadBuildConfigurationRequested()
{
    const QString startDir = m_scene ? m_scene->activeModelDirectory() : QString();
    const QString fileName = QFileDialog::getOpenFileName(
        this,
        tr("Select Unified Build & Laser Styles JSONC"),
        startDir,
        tr("JSON / JSONC Files (*.json);;All Files (*)")
    );

    if (fileName.isEmpty()) {
        appendLogMessage(QStringLiteral("-No JSON configuration file selected."));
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
        QString(),
        tr("JSON Files (*.json);;All Files (*)")
    );

    if (fileName.isEmpty()) {
        appendLogMessage(QStringLiteral("-No JSON configuration file selected."));
        return;
    }

    appendLogMessage(QStringLiteral("-Selected Styles File: ") + QFileInfo(fileName).fileName());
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
