#ifndef MARCSLM_PRESENTATION_WIDGETS_LAYERPREVIEWWINDOW_HPP
#define MARCSLM_PRESENTATION_WIDGETS_LAYERPREVIEWWINDOW_HPP

#include "SvgVectorCanvasWidget.hpp"
#include "../../core/svg/OuterPerimeterExtractor.hpp"
#include "../../core/svg/SvgLayerData.hpp"
#include "../../infrastructure/vtk/LayerWireframeViewport.hpp"

#include <QPointer>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <array>
#include <atomic>
#include <list>
#include <memory>
#include <unordered_map>
#include <vector>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QSlider;
class QSpinBox;
class QSplitter;
class QThread;
class QTimer;

namespace MarcSLM {
namespace Presentation {

/**
 * @brief Commercial-grade modeless DMLS Layer Preview window providing:
 *  1. Auto-discovered & readily accessible Layers folder bar (with recent runs, Browse, Refresh, Open).
 *  2. High-zoom (10% - 50,000%) crisp 2D SVG scan-vector inspection with preserved zoom/pan & LRU cache.
 *  3. Async 2D-to-3D outermost-perimeter wireframe extraction in an interactive VTK 3D viewport.
 *  4. Flicker-free "Animate 3D" layer-by-layer build animation synchronized two-way with the 2D slider.
 */
class LayerPreviewWindow : public QWidget {
    Q_OBJECT

public:
    enum class ViewMode {
        View2D = 0,
        SplitView = 1,
        View3D = 2
    };

    explicit LayerPreviewWindow(QWidget* parent = nullptr);
    ~LayerPreviewWindow() override;

    LayerPreviewWindow(const LayerPreviewWindow&) = delete;
    LayerPreviewWindow& operator=(const LayerPreviewWindow&) = delete;

    /**
     * @brief Synchronizes build parameters and auto-discovers the active Layers folder.
     * @param outputSearchRoot Directory where slicer writes `*_SvgLayers_Slm*` subfolders (e.g. `<exeDir>/OutPut`).
     * @param layerThicknessMm Active global layer thickness from BuildPlateScene.
     * @param plateRadiusMm    Active build-plate radius in mm.
     * @param autoSwitchToNewest If true, switches automatically if a newer slice folder is detected.
     */
    void syncWithSlicerContext(const QString& outputSearchRoot,
                               double layerThicknessMm,
                               double plateRadiusMm,
                               bool autoSwitchToNewest = true);

    bool loadLayersFolder(const QString& folderPath, bool preserveViewIfSameFolder = false);
    QString activeLayersFolder() const { return m_activeFolderPath; }

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    struct LayerFileEntry {
        QString fileName;
        QString fullPath;
        int extractedLayerNumber = 0;
    };

    void setupUi();
    void applyWindowStylesheet();
    void populateDiscoveredFolders(const QString& searchRoot, QString& outNewestFolder);
    void saveRecentFolderToSettings(const QString& folderPath);

    std::shared_ptr<const Svg::SvgLayerData> getOrLoadLayerData(int index);
    void clearLayerCache();

    void setCurrentLayerIndex(int index, bool fromAnimation = false);
    double layerZHeightMm(int index, const Svg::SvgLayerData* loadedData = nullptr) const noexcept;
    void updateLayerTelemetryUi(int index, const Svg::SvgLayerData* layerData);
    void updateLegendSwatches();

    void setViewMode(ViewMode mode);

    // 2D-to-3D async wireframe reconstruction
    void startWireframeBuild(bool autoStart3DAnimation);
    void cancelWireframeWorkerAndWait();

    // 2D & 3D animation controllers
    void toggleAnimate3D();
    void stopAndResetAnimation();
    void onAnimationTick();
    void togglePlay2D();

    static constexpr std::size_t kMaxCachedLayers = 64;

    QString m_outputSearchRoot;
    QString m_activeFolderPath;
    double m_layerThicknessMm = 0.20;
    double m_plateRadiusMm = 80.0;

    std::vector<LayerFileEntry> m_layerFiles;
    int m_currentLayerIndex = 0;
    bool m_updatingLayerControls = false;
    bool m_updatingZoomControls = false;

    // Bounded LRU cache of parsed SvgLayerData
    struct CacheNode {
        std::shared_ptr<const Svg::SvgLayerData> data;
        std::list<int>::iterator lruIt;
    };
    std::list<int> m_lruList;
    std::unordered_map<int, CacheNode> m_layerCache;

    // Async 2D-to-3D worker state
    QPointer<QThread> m_wireframeThread;
    std::shared_ptr<std::atomic<bool>> m_wireframeCancelFlag;
    bool m_wireframeDirty = true;
    bool m_turntableOrbitEnabled = false;

    // Playback state
    QTimer* m_animTimer = nullptr;
    bool m_isAnimating3D = false;
    bool m_isPlaying2D = false;

    // Top bar: Layers Folder controls
    QComboBox* m_folderCombo = nullptr;
    QPushButton* m_btnBrowseFolder = nullptr;
    QPushButton* m_btnRefreshFolder = nullptr;
    QPushButton* m_btnOpenExplorer = nullptr;

    // Action bar: View modes, 2D-to-3D, Animate 3D, Canvas toggles
    QButtonGroup* m_viewModeGroup = nullptr;
    QPushButton* m_btnView2D = nullptr;
    QPushButton* m_btnViewSplit = nullptr;
    QPushButton* m_btnView3D = nullptr;
    ViewMode m_viewMode = ViewMode::View2D;

    QPushButton* m_btnBuild3D = nullptr;
    QPushButton* m_btnAnimate3D = nullptr;
    QPushButton* m_btnStopAnim = nullptr;
    QComboBox* m_cmbAnimSpeed = nullptr;
    QCheckBox* m_chkAnimLoop = nullptr;
    QProgressBar* m_buildProgressBar = nullptr;

    QCheckBox* m_chkDarkTheme = nullptr;
    QCheckBox* m_chkCosmeticStrokes = nullptr;
    QCheckBox* m_chkOnionSkin = nullptr;
    QPushButton* m_btnToggleInspector = nullptr;

    // Center splitter & viewports
    QSplitter* m_mainSplitter = nullptr;
    SvgVectorCanvasWidget* m_canvas2D = nullptr;
    QWidget* m_pane3D = nullptr;
    Infrastructure::LayerWireframeViewport* m_viewport3D = nullptr;
    QCheckBox* m_chkTurntable3D = nullptr;
    QComboBox* m_cmbColorMode3D = nullptr;
    QCheckBox* m_chkBuildPlane3D = nullptr;

    // Right inspector sidebar
    QWidget* m_inspectorPanel = nullptr;
    std::array<QCheckBox*, Svg::kScanVectorGroupCount> m_groupChecks{};
    std::array<QLabel*, Svg::kScanVectorGroupCount> m_groupSwatches{};
    std::array<QLabel*, Svg::kScanVectorGroupCount> m_groupCounts{};

    QLabel* m_lblStatFile = nullptr;
    QLabel* m_lblStatZ = nullptr;
    QLabel* m_lblStatSegments = nullptr;
    QLabel* m_lblStatBounds = nullptr;

    QDoubleSpinBox* m_spinZStep = nullptr;
    QCheckBox* m_chkIncludeSupports3D = nullptr;
    QCheckBox* m_chkIncludeHoles3D = nullptr;
    QPushButton* m_btnRebuild3D = nullptr;
    QLabel* m_lblWireframeSummary = nullptr;

    // Bottom navigation & zoom bar
    QPushButton* m_btnPlay2D = nullptr;
    QPushButton* m_btnFirstLayer = nullptr;
    QPushButton* m_btnPrevLayer = nullptr;
    QSlider* m_layerSlider = nullptr;
    QPushButton* m_btnNextLayer = nullptr;
    QPushButton* m_btnLastLayer = nullptr;
    QSpinBox* m_layerSpin = nullptr;
    QLabel* m_lblLayerTotal = nullptr;
    QLabel* m_lblZReadout = nullptr;
    QLabel* m_lblFileNameBadge = nullptr;

    QPushButton* m_btnZoomOut = nullptr;
    QSlider* m_zoomSlider = nullptr;
    QPushButton* m_btnZoomIn = nullptr;
    QLabel* m_lblZoomPercent = nullptr;
    QPushButton* m_btnFitPart = nullptr;
    QPushButton* m_btnFitPlate = nullptr;
    QLabel* m_lblCursorCoords = nullptr;
};

} // namespace Presentation
} // namespace MarcSLM

#endif // MARCSLM_PRESENTATION_WIDGETS_LAYERPREVIEWWINDOW_HPP
