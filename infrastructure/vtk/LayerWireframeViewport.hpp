#ifndef MARCSLM_INFRASTRUCTURE_VTK_LAYERWIREFRAMEVIEWPORT_HPP
#define MARCSLM_INFRASTRUCTURE_VTK_LAYERWIREFRAMEVIEWPORT_HPP

#include "../../core/svg/SvgLayerData.hpp"

#include <QVTKOpenGLNativeWidget.h>

#include <vtkActor.h>
#include <vtkCallbackCommand.h>
#include <vtkLookupTable.h>
#include <vtkOrientationMarkerWidget.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkRenderer.h>
#include <vtkScalarBarActor.h>
#include <vtkSmartPointer.h>

#include <vector>

namespace MarcSLM {
namespace Infrastructure {

/**
 * @brief Interactive VTK 3D wireframe viewport for reconstructed 2D-to-3D DMLS layer contours
 *        and flicker-free progressive layer-by-layer build animation ("Animate 3D").
 *
 * Uses a single shared vtkPoints pool and batched vtkPolyData actors (zero per-layer actor bloat,
 * zero point buffer reallocation during animation ticks, and strict vtkSmartPointer RAII).
 */
class LayerWireframeViewport : public QVTKOpenGLNativeWidget {
    Q_OBJECT

public:
    enum class CameraPreset {
        Isometric = 0,
        Top,
        Front,
        Back,
        Left,
        Right
    };

    enum class ColorMode {
        ZHeightGradient = 0,
        UniformCyan
    };

    explicit LayerWireframeViewport(QWidget* parent = nullptr);
    ~LayerWireframeViewport() override;

    LayerWireframeViewport(const LayerWireframeViewport&) = delete;
    LayerWireframeViewport& operator=(const LayerWireframeViewport&) = delete;

    void setBuildPlateRadius(double radiusMm);
    double buildPlateRadius() const noexcept { return m_plateRadiusMm; }

    /**
     * @brief Populates the master 3D wireframe stack from extracted 2D outer-perimeter layers.
     */
    void setWireframeLayers(const std::vector<Svg::WireframeLayer3D>& layers,
                            double plateRadiusMm,
                            bool fitCamera = true);

    /**
     * @brief Rescales layer Z heights in-place without re-parsing SVG files.
     */
    void rescaleLayerZStep(double zStepMm);

    void clearWireframe();
    bool hasWireframe() const noexcept { return !m_layerSlices.empty() && m_totalLoopCount > 0; }
    int layerCount() const noexcept { return static_cast<int>(m_layerSlices.size()); }
    std::size_t totalLoopCount() const noexcept { return m_totalLoopCount; }
    std::size_t totalVertexCount() const noexcept { return m_totalVertexCount; }

    /**
     * @brief Flicker-free progressive reveal for "Animate 3D" and active-layer slider sync.
     * @param maxVisibleLayer Highest layer index visible in the 3D stack (0..layerCount-1, or -1 for all).
     * @param highlightLayer  Active layer index highlighted in bright accent + recoater plane (-1 for none).
     */
    void setLayerVisibilityState(int maxVisibleLayer, int highlightLayer);

    void setColorMode(ColorMode mode);
    ColorMode colorMode() const noexcept { return m_colorMode; }

    void setShowBuildPlane(bool show);
    bool showBuildPlane() const noexcept { return m_showBuildPlane; }

    void setDarkBackground(bool dark);

    void setCameraPreset(CameraPreset preset);
    void fitAll();
    void orbitAzimuth(double deltaDegrees);

signals:
    void userCameraInteraction();

private:
    struct LoopCellSlice {
        vtkIdType firstPointId = 0;
        vtkIdType pointCount = 0;
        int layerNumber = 0;
        float zHeightMm = 0.0f;
        bool isSupport = false;
    };

    void rebuildBuildPlateActors();
    void buildColorLookupTable();
    void refreshDisplayedCells();
    void updateColorModeVisuals();
    void requestRender();

    double m_plateRadiusMm = 80.0;
    ColorMode m_colorMode = ColorMode::ZHeightGradient;
    bool m_showBuildPlane = true;
    bool m_darkBackground = true;

    int m_maxVisibleLayer = -1; // -1 = show all layers
    int m_highlightLayer = 0;
    double m_zMinMm = 0.0;
    double m_zMaxMm = 1.0;
    std::size_t m_totalLoopCount = 0;
    std::size_t m_totalVertexCount = 0;

    std::vector<std::vector<LoopCellSlice>> m_layerSlices;
    std::vector<double> m_layerZHeights;
    std::vector<int> m_layerNumbers;

    vtkSmartPointer<vtkRenderer> m_renderer;
    vtkSmartPointer<vtkOrientationMarkerWidget> m_axesWidget;
    vtkSmartPointer<vtkCallbackCommand> m_interactionObserver;

    // Build-plate reference actors
    vtkSmartPointer<vtkActor> m_plateDiskActor;
    vtkSmartPointer<vtkActor> m_plateGridActor;
    vtkSmartPointer<vtkActor> m_buildPlaneActor;

    // Shared master points & batched wireframe actors
    vtkSmartPointer<vtkPoints> m_masterPoints;
    vtkSmartPointer<vtkLookupTable> m_zLookupTable;
    vtkSmartPointer<vtkScalarBarActor> m_scalarBarActor;

    vtkSmartPointer<vtkPolyData> m_partPolyData;
    vtkSmartPointer<vtkPolyDataMapper> m_partMapper;
    vtkSmartPointer<vtkActor> m_partActor;

    vtkSmartPointer<vtkPolyData> m_supportPolyData;
    vtkSmartPointer<vtkPolyDataMapper> m_supportMapper;
    vtkSmartPointer<vtkActor> m_supportActor;

    vtkSmartPointer<vtkPolyData> m_activeLayerPolyData;
    vtkSmartPointer<vtkPolyDataMapper> m_activeLayerMapper;
    vtkSmartPointer<vtkActor> m_activeLayerActor;
};

} // namespace Infrastructure
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_VTK_LAYERWIREFRAMEVIEWPORT_HPP
