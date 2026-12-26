#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QDockWidget>
#include <QFileDialog>
#include <QSlider>
#include <QTextEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QToolButton>
#include <QElapsedTimer>
#include <QPointer>
#include <QTemporaryDir>
#include <QUndoStack>

#include <filesystem>
#include <memory>
#include <vector>
#include <utility>
#include <cstring>

#include "MarcAPIInterface.h"
#include "ConfigDialog.h"
#include "MarcUtils.hpp"
#include "StlLoader.h"
#include "OrientationOptimizerInterface.h"
#include "OrientationOptimizer.h"
#include "toDllFromDll.h"
#include "../core/config/BuildConfig.hpp"
#include "../core/config/BuildConfigSummary.hpp"
#include "../infrastructure/MarcApiService.hpp"
#include "../infrastructure/config/JsoncConfigReader.hpp"
#include "../infrastructure/scene/BuildPlateScene.hpp"
#include "../infrastructure/scene/SupportPreviewController.hpp"
#include "../infrastructure/vtk/BuildPlateViewport.hpp"
#include "../presentation/widgets/GlobalSettingsDialog.hpp"
#include "../presentation/widgets/LayerPreviewWindow.hpp"
#include "../presentation/widgets/PartConfigDialog.hpp"
#include "../presentation/widgets/SceneObjectListWidget.hpp"
#include "../presentation/widgets/TransformInspectorWidget.hpp"
#include "../presentation/widgets/IndustrialRibbonBar.hpp"
#include "../presentation/theme/ThemeManager.hpp"
#include "../presentation/commands/SceneCommands.hpp"

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QThread;

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    // UI interaction handlers
    void onToggleSidebarClicked();
    void onSettingsButtonClicked();
    void onAddConfigsButtonClicked();
    void onShowHatchesButtonClicked();
    void onSliceButtonClicked();
    void onGenerateSupportsButtonClicked();
    void openPartParametersDialog(const QList<int>& partIds);

    // File operations
    void onLoadSTLModelsRequested();
    void onLoadBuildConfigurationRequested();
    void onLoadBuildStyleRequested();
    void onLayerViewerRequested();

    // Logging
    void appendLogMessage(const QString& message);

private:
    // ==================== UI Components ====================
    Ui::MainWindow *ui = nullptr;
    MarcSLM::Presentation::IndustrialRibbonBar *m_ribbon = nullptr;
    QDockWidget *m_modelsDock = nullptr;
    QDockWidget *m_inspectorDock = nullptr;
    QDockWidget *m_logDock = nullptr;

    // Ribbon bar controls
    QPushButton *btnMenu = nullptr;
    QPushButton *btnHome = nullptr;
    QPushButton *btnSettings = nullptr;
    QPushButton *btnConfigIni = nullptr;
    QPushButton *btnSlice = nullptr;
    QPushButton *btnGenerateSupports = nullptr;
    QPushButton *btnShowHatches = nullptr;
    QCheckBox *chkAutoSupports = nullptr;
    QComboBox *cmbPlacementMode = nullptr;

    // Viewport support controls
    QPushButton *btnToggleSupportsVis = nullptr;
    QComboBox *cmbSupportStyle = nullptr;
    QSlider *sldSupportOpacity = nullptr;

    // Sidebars & statistics labels
    QWidget *leftSidebar = nullptr;
    QWidget *contentArea = nullptr;
    QLabel *m_modelCountLabel = nullptr;
    QLabel *m_configStatusLabel = nullptr;
    QLabel *m_dllAbiStatusLabel = nullptr;

    // Core scene, viewport, presentation widgets & DLL services
    MarcSLM::Scene::BuildPlateScene *m_scene = nullptr;
    QUndoStack *m_undoStack = nullptr;
    std::unique_ptr<MarcSLM::Infrastructure::MarcApiService> m_apiService;
    MarcSLM::Infrastructure::SupportPreviewController *m_supportController = nullptr;
    MarcSLM::Infrastructure::BuildPlateViewport *m_viewport = nullptr;
    MarcSLM::Presentation::SceneObjectListWidget *m_objectList = nullptr;
    MarcSLM::Presentation::TransformInspectorWidget *m_transformInspector = nullptr;

    QVBoxLayout *viewerLayout = nullptr;
    QTextEdit *textEdit = nullptr;
    QProgressBar *progressBar = nullptr;
    QLabel *m_coordLabel = nullptr;
    QLabel *m_sceneStatusLabel = nullptr;
    QPointer<QThread> m_sliceThread;

    // Dialogs & modeless inspectors
    ConfigDialog *configDialog = nullptr;
    MarcSLM::Presentation::GlobalSettingsDialog *m_globalSettingsDialog = nullptr;
    MarcSLM::Presentation::PartConfigDialog *m_partConfigDialog = nullptr;
    QPointer<MarcSLM::Presentation::LayerPreviewWindow> m_layerPreviewWindow;

    // ==================== State & Configuration ====================
    bool isSidebarCollapsed = false;
    QPushButton *currentActiveButton = nullptr;

    std::filesystem::path buildConfigFilePath;
    std::filesystem::path buildStylesFilePath;
    MarcSLM::Config::BuildConfigSummary m_buildConfigSummary{};
    bool m_hasLoadedConfig = false;
    MarcPlacementMode m_placementMode = MARC_PLACEMENT_GUI_EXPLICIT_XYZ;
    std::unique_ptr<QTemporaryDir> m_sliceStagingDir;

    // ==================== UI Setup Methods ====================
    void setupUserInterface(QWidget *centralWidget);
    void createRibbonBar(QVBoxLayout *mainLayout, QWidget *centralWidget);
    void createLeftSidebar(QWidget *centralWidget, QHBoxLayout *horizontalLayout);
    void createContentArea(QWidget *centralWidget, QHBoxLayout *horizontalLayout);
    void createRightSidebar(QWidget *centralWidget, QHBoxLayout *horizontalLayout);
    void connectSignalsAndSlots();
    void applyStylesheets();

    // ==================== Sidebar & Status Helpers ====================
    void activateButton(QPushButton *button);
    void animateSidebarToggle();
    void updateSidebarStatistics();
    void updateProgressDisplay(const QString& message, int percent);

    // ==================== Model & Slicing Operations ====================
    void importModelFiles(const QStringList& paths);
    void applyAndActivateGlobalConfig(const QString& configFilePath, const MarcSLM::Config::BuildConfig& config);
    bool ensureActiveGlobalConfigOnDisk();
    bool buildSliceJobRequest(MarcSLM::Infrastructure::MarcJobRequest& outRequest);
    void logSliceJobPlacementSummary(const MarcSLM::Infrastructure::MarcJobRequest& request);

    // ==================== Utilities ====================
    void orientationOptimization();
    void restoreWorkspaceState();
    void saveWorkspaceState();
    void applyApplicationTheme();
};

#endif // MAINWINDOW_H
