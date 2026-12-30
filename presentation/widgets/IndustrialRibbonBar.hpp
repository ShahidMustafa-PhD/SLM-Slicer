#ifndef MARCSLM_PRESENTATION_WIDGETS_INDUSTRIALRIBBONBAR_HPP
#define MARCSLM_PRESENTATION_WIDGETS_INDUSTRIALRIBBONBAR_HPP

#include "../../infrastructure/vtk/BuildPlateViewport.hpp"
#include "../../marc_qtsrc/MarcAPIInterface.h"

#include <QWidget>
#include <vector>

class QAction;
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QSlider;
class QStackedWidget;
class QTabBar;
class QToolButton;

namespace MarcSLM {
namespace Presentation {

/**
 * @brief Commercial CAD / Additive Manufacturing Top Ribbon Bar with:
 *  - Quick Access Toolbar (Add STL, Undo, Redo, Global Settings, Hero Quick Slice, Theme, Collapse)
 *  - 7 Structured Workflow Tabs: File | Edit | Prepare | Supports | Slice | View | Settings
 *  - Glossy elevated command-group cards with multi-color HiDPI SVG icons
 *  - 1-to-1 signal bindings and contextual enablement for every MarcSLM capability
 */
class IndustrialRibbonBar : public QWidget {
    Q_OBJECT

public:
    enum TabIndex {
        TabFile = 0,
        TabEdit = 1,
        TabPrepare = 2,
        TabSupports = 3,
        TabSlice = 4,
        TabView = 5,
        TabSettings = 6
    };

    explicit IndustrialRibbonBar(QWidget* parent = nullptr);
    ~IndustrialRibbonBar() override = default;

    // Bindings to QUndoStack and QDockWidget toggle actions
    void bindUndoRedoActions(QAction* undoAction, QAction* redoAction);
    void bindDockViewActions(QAction* modelsDockAction,
                             QAction* inspectorDockAction,
                             QAction* logDockAction);

    // Live UI state synchronization
    void updateSceneContext(int totalPartCount, int selectedPartCount, bool anySupportsExist);
    void updateJobBusyState(bool slicingBusy, bool supportPreviewBusy);
    void updateV22InterconversionState(bool canConvertFile,
                                       bool canExportLoaded,
                                       const QString& unavailableReason = QString());
    void setMachineProfiles(const QStringList& profileLabels, int selectedIndex);
    void updateMachineControlState(bool machineRunning,
                                   const QString& statusBadgeText,
                                   bool hasSliceReadyToSend);
    void setActiveGizmoMode(Infrastructure::GizmoMode mode);
    void setRibbonCollapsed(bool collapsed, bool persist = true);
    bool isRibbonCollapsed() const noexcept { return m_collapsed; }
    void refreshThemeIndicators(bool darkTheme);

    // Embedded support & placement controls state getters/setters
    void setAutoSupportsChecked(bool checked);
    void setSupportsVisibleChecked(bool visible);
    void setPlacementModeValue(MarcPlacementMode mode);

signals:
    // File & Configuration
    void addModelsRequested();
    void clearBuildPlateRequested();
    void loadConfigJsonRequested();
    void convertMeshRequested();
    void exportSelectedModelRequested(int targetMeshFormat);
    void exitRequested();

    // Edit & Part Placement
    void duplicateSelectedRequested();
    void deleteSelectedRequested();
    void selectAllRequested();
    void clearSelectionRequested();
    void autoArrangeRequested();
    void seatOnPlateRequested();
    void centerOnPlateRequested();
    void resetRotationRequested();
    void editPartParametersRequested();

    // Prepare (Gizmo & Placement Ownership)
    void gizmoModeSelected(MarcSLM::Infrastructure::GizmoMode mode);
    void placementModeChanged(MarcPlacementMode mode);

    // Supports
    void generateSupportsRequested();
    void autoUpdateSupportsToggled(bool enabled);
    void clearAllSupportsRequested();
    void supportsVisibilityToggled(bool visible);
    void supportDisplayStyleChanged(MarcSLM::Infrastructure::SupportDisplayStyle style);
    void supportOpacityChanged(double opacity01);

    // Slice & Inspection
    void sliceRequested();
    void cancelJobRequested();
    void layerPreviewRequested();
    void openOutputFolderRequested();
    void openMachineControlRequested();
    void sendSliceToMachineRequested();
    void machineProfileChanged(int profileIndex);

    // View & Workspace
    void fitAllRequested();
    void focusSelectedRequested();
    void cameraPresetRequested(MarcSLM::Infrastructure::BuildPlateViewport::CameraPreset preset);
    void clearLogRequested();
    void toggleThemeRequested();

    // Settings
    void openGlobalSettingsRequested(int initialTabIndex);

private:
    void buildUi();
    void refreshInterconversionEnablement();
    QWidget* buildFileTab();
    QWidget* buildEditTab();
    QWidget* buildPrepareTab();
    QWidget* buildSupportsTab();
    QWidget* buildSliceTab();
    QWidget* buildViewTab();
    QWidget* buildSettingsTab();

    static QFrame* createGroupCard(const QString& title, QWidget* parent, QLayout*& outContentLayout);
    static QToolButton* createLargeButton(const QString& text,
                                          const QString& svgResourcePath,
                                          const QString& tooltip,
                                          QWidget* parent,
                                          bool isHeroSlice = false);
    static QToolButton* createCompactButton(const QString& text,
                                            const QString& svgResourcePath,
                                            const QString& tooltip,
                                            QWidget* parent);

    QTabBar* m_tabBar = nullptr;
    QStackedWidget* m_tabPages = nullptr;
    bool m_collapsed = false;

    // Quick Access controls
    QToolButton* m_qatUndoBtn = nullptr;
    QToolButton* m_qatRedoBtn = nullptr;
    QToolButton* m_qatSliceBtn = nullptr;
    QToolButton* m_qatMachineBtn = nullptr;
    QToolButton* m_qatThemeBtn = nullptr;
    QToolButton* m_collapseBtn = nullptr;

    // Undo / Redo on Edit tab
    QToolButton* m_editUndoBtn = nullptr;
    QToolButton* m_editRedoBtn = nullptr;

    // Contextual buttons updated via updateSceneContext / updateJobBusyState
    std::vector<QWidget*> m_requireNonEmptyPlate;
    std::vector<QWidget*> m_requireAnySelection;
    std::vector<QWidget*> m_requireSingleSelection;

    // Gizmo mode exclusive button group
    QButtonGroup* m_gizmoButtonGroup = nullptr;
    QComboBox* m_placementCombo = nullptr;

    // Support controls
    QToolButton* m_btnGenerateSupports = nullptr;
    QCheckBox* m_chkAutoSupports = nullptr;
    QToolButton* m_btnClearSupports = nullptr;
    QToolButton* m_btnSupportsVis = nullptr;
    QComboBox* m_cmbSupportStyle = nullptr;
    QSlider* m_sldSupportOpacity = nullptr;

    // Slice controls
    QToolButton* m_btnHeroSlice = nullptr;
    QToolButton* m_btnCancelJob = nullptr;

    // View dock toggle buttons & theme button
    QToolButton* m_btnDockModels = nullptr;
    QToolButton* m_btnDockInspector = nullptr;
    QToolButton* m_btnDockLog = nullptr;
    QToolButton* m_btnViewTheme = nullptr;

    // ABI v2.2 Mesh Interconversion & Export controls
    QToolButton* m_btnConvertMesh = nullptr;
    QToolButton* m_btnExportSelected = nullptr;
    bool m_v22CanConvert = false;
    bool m_v22CanExport = false;
    QString m_v22UnavailableReason;
    int m_cachedSelectedCount = 0;
    bool m_cachedAnyJobBusy = false;

    // Integrated Machine Control Suite controls
    QToolButton* m_btnOpenMachine = nullptr;
    QToolButton* m_btnSendSlice = nullptr;
    QComboBox* m_machineProfileCombo = nullptr;
    QLabel* m_machineStateBadge = nullptr;
    bool m_hasSliceReadyForMachine = false;
};

} // namespace Presentation
} // namespace MarcSLM

#endif // MARCSLM_PRESENTATION_WIDGETS_INDUSTRIALRIBBONBAR_HPP
