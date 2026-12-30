#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QDockWidget>
#include <QFileDialog>
#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QPointer>
#include <QProgressBar>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QUndoStack>

#include <filesystem>
#include <memory>
#include <utility>
#include <vector>

#include "MarcAPIInterface.h"
#include "../core/config/BuildConfig.hpp"
#include "../core/config/BuildConfigSummary.hpp"
#include "../core/io/MarcMeshIoContract.hpp"
#include "../core/machine/MachineProfile.hpp"
#include "../infrastructure/MarcApiService.hpp"
#include "../infrastructure/config/JsoncConfigReader.hpp"
#include "../infrastructure/io/PreviewProxyCache.hpp"
#include "../infrastructure/machine/MachineControlBridge.hpp"
#include "../infrastructure/paths/SuitePaths.hpp"
#include "../infrastructure/scene/BuildPlateScene.hpp"
#include "../infrastructure/scene/SupportPreviewController.hpp"
#include "../infrastructure/vtk/BuildPlateViewport.hpp"
#include "../presentation/commands/SceneCommands.hpp"
#include "../presentation/theme/ThemeManager.hpp"
#include "../presentation/widgets/GlobalSettingsDialog.hpp"
#include "../presentation/widgets/IndustrialRibbonBar.hpp"
#include "../presentation/widgets/LayerPreviewWindow.hpp"
#include "../presentation/widgets/MeshInterconversionDialog.hpp"
#include "../presentation/widgets/PartConfigDialog.hpp"
#include "../presentation/widgets/SceneObjectListWidget.hpp"
#include "../presentation/widgets/TransformInspectorWidget.hpp"

class QPushButton;
class QThread;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    // UI interaction handlers
    void onSettingsButtonClicked(int initialTabIndex = 0);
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
    // ==================== Industrial Ribbon & Dockable Workspace ====================
    MarcSLM::Presentation::IndustrialRibbonBar *m_ribbon = nullptr;
    QDockWidget *m_modelsDock = nullptr;
    QDockWidget *m_inspectorDock = nullptr;
    QDockWidget *m_logDock = nullptr;

    // Core scene, viewport, presentation widgets & DLL services
    MarcSLM::Scene::BuildPlateScene *m_scene = nullptr;
    QUndoStack *m_undoStack = nullptr;
    std::unique_ptr<MarcSLM::Infrastructure::MarcApiService> m_apiService;
    std::unique_ptr<MarcSLM::Infrastructure::PreviewProxyCache> m_previewProxyCache;
    MarcSLM::Infrastructure::SupportPreviewController *m_supportController = nullptr;
    MarcSLM::Infrastructure::MachineControlBridge *m_machineBridge = nullptr;
    MarcSLM::Infrastructure::BuildPlateViewport *m_viewport = nullptr;
    MarcSLM::Presentation::SceneObjectListWidget *m_objectList = nullptr;
    MarcSLM::Presentation::TransformInspectorWidget *m_transformInspector = nullptr;

    // Console & Status Bar telemetry pills
    QTextEdit *textEdit = nullptr;
    QProgressBar *progressBar = nullptr;
    QLabel *m_modelCountLabel = nullptr;
    QLabel *m_configStatusLabel = nullptr;
    QLabel *m_dllAbiStatusLabel = nullptr;
    QPushButton *m_machineStatusBtn = nullptr;
    QLabel *m_sceneStatusLabel = nullptr;
    QLabel *m_coordLabel = nullptr;
    QPointer<QThread> m_sliceThread;
    QPointer<QThread> m_importThread;

    // Dialogs & modeless inspectors
    MarcSLM::Presentation::GlobalSettingsDialog *m_globalSettingsDialog = nullptr;
    MarcSLM::Presentation::PartConfigDialog *m_partConfigDialog = nullptr;
    MarcSLM::Presentation::MeshInterconversionDialog *m_interconvertDialog = nullptr;
    QPointer<MarcSLM::Presentation::LayerPreviewWindow> m_layerPreviewWindow;

    // ==================== State & Configuration ====================
    std::filesystem::path buildConfigFilePath;
    std::filesystem::path buildStylesFilePath;
    MarcSLM::Config::BuildConfigSummary m_buildConfigSummary{};
    bool m_hasLoadedConfig = false;
    MarcPlacementMode m_placementMode = MARC_PLACEMENT_GUI_EXPLICIT_XYZ;
    std::unique_ptr<QTemporaryDir> m_sliceStagingDir;
    std::vector<MarcSLM::Core::Machine::MachineProfile> m_machineProfiles;
    int m_selectedMachineIndex = 0;
    QString m_lastExportedMarcPath;
    QString m_activeSliceOutputDir;

    // ==================== UI Setup & Theme Helpers ====================
    void setupUserInterface();
    void connectSignalsAndSlots();
    void updateSidebarStatistics();
    void updateProgressDisplay(const QString& message, int percent);
    void restoreWorkspaceState();
    void saveWorkspaceState();
    void applyApplicationTheme();

    // ==================== Model & Slicing Operations ====================
    void importModelFiles(const QStringList& paths);
    void applyAndActivateGlobalConfig(const QString& configFilePath, const MarcSLM::Config::BuildConfig& config);
    bool ensureActiveGlobalConfigOnDisk();
    bool buildSliceJobRequest(MarcSLM::Infrastructure::MarcJobRequest& outRequest);
    void logSliceJobPlacementSummary(const MarcSLM::Infrastructure::MarcJobRequest& request);

    // ==================== ABI v2.2 Multi-Format & Interconversion ====================
    void applyAbiCapabilitiesToUi(const MarcSLM::Infrastructure::MarcApiCapabilities& caps);
    void openMeshInterconversionDialog();
    void openExportLoadedModelDialog(int partId, MarcMeshFormat targetFormat);
    bool buildExportSeedRequest(int partId,
                                MarcSLM::Infrastructure::LoadedModelExportRequest& outRequest);
    void reimportPartWithOptions(int partId, int povAxisMode, double unitScaleOverride);
    bool isJobBusy() const noexcept;

    // ==================== Integrated Machine Control Suite ====================
    void openOrFocusMachineControl(bool sendLatestSlice);
    void onMachineProfileSelected(int index, bool persist = true);
    void refreshMachineControlUiState();
    void bringSlicerWindowToForeground();
    QString activeSliceOutputDirectory() const;
};

#endif // MAINWINDOW_H
