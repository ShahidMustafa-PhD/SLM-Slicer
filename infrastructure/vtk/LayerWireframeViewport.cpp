#include "LayerWireframeViewport.hpp"

#include <vtkAxesActor.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkCellData.h>
#include <vtkCommand.h>
#include <vtkDiskSource.h>
#include <vtkFloatArray.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkNew.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkTextProperty.h>

#include <algorithm>
#include <cmath>

namespace MarcSLM {
namespace Infrastructure {

namespace {
constexpr double kPi = 3.14159265358979323846;
} // namespace

LayerWireframeViewport::LayerWireframeViewport(QWidget* parent)
    : QVTKOpenGLNativeWidget(parent)
    , m_renderer(vtkSmartPointer<vtkRenderer>::New())
    , m_masterPoints(vtkSmartPointer<vtkPoints>::New())
    , m_zLookupTable(vtkSmartPointer<vtkLookupTable>::New())
    , m_scalarBarActor(vtkSmartPointer<vtkScalarBarActor>::New())
    , m_partPolyData(vtkSmartPointer<vtkPolyData>::New())
    , m_partMapper(vtkSmartPointer<vtkPolyDataMapper>::New())
    , m_partActor(vtkSmartPointer<vtkActor>::New())
    , m_supportPolyData(vtkSmartPointer<vtkPolyData>::New())
    , m_supportMapper(vtkSmartPointer<vtkPolyDataMapper>::New())
    , m_supportActor(vtkSmartPointer<vtkActor>::New())
    , m_activeLayerPolyData(vtkSmartPointer<vtkPolyData>::New())
    , m_activeLayerMapper(vtkSmartPointer<vtkPolyDataMapper>::New())
    , m_activeLayerActor(vtkSmartPointer<vtkActor>::New())
{
    setFocusPolicy(Qt::StrongFocus);

    auto renderWindow = vtkSmartPointer<vtkGenericOpenGLRenderWindow>::New();
    m_renderer->SetBackground(0.08, 0.10, 0.13);
    m_renderer->SetBackground2(0.13, 0.16, 0.21);
    m_renderer->GradientBackgroundOn();
    m_renderer->AutomaticLightCreationOn();
    renderWindow->AddRenderer(m_renderer);
    setRenderWindow(renderWindow);

    auto style = vtkSmartPointer<vtkInteractorStyleTrackballCamera>::New();
    interactor()->SetInteractorStyle(style);

    // Observe mouse interactions so turntable orbit yields immediately when user grabs camera
    m_interactionObserver = vtkSmartPointer<vtkCallbackCommand>::New();
    m_interactionObserver->SetClientData(this);
    m_interactionObserver->SetCallback([](vtkObject*, unsigned long, void* clientData, void*) {
        auto* self = static_cast<LayerWireframeViewport*>(clientData);
        if (self) {
            emit self->userCameraInteraction();
        }
    });
    interactor()->AddObserver(vtkCommand::LeftButtonPressEvent, m_interactionObserver);
    interactor()->AddObserver(vtkCommand::RightButtonPressEvent, m_interactionObserver);
    interactor()->AddObserver(vtkCommand::MiddleButtonPressEvent, m_interactionObserver);
    interactor()->AddObserver(vtkCommand::MouseWheelForwardEvent, m_interactionObserver);
    interactor()->AddObserver(vtkCommand::MouseWheelBackwardEvent, m_interactionObserver);

    buildColorLookupTable();
    rebuildBuildPlateActors();

    // Part outer-perimeter batched wireframe actor
    m_partPolyData->SetPoints(m_masterPoints);
    m_partMapper->SetInputData(m_partPolyData);
    m_partMapper->SetLookupTable(m_zLookupTable);
    m_partMapper->SetScalarModeToUseCellData();
    m_partMapper->UseLookupTableScalarRangeOn();
    m_partActor->SetMapper(m_partMapper);
    m_partActor->GetProperty()->SetLighting(false);
    m_partActor->GetProperty()->SetLineWidth(1.6f);
    m_partActor->GetProperty()->SetColor(0.22, 0.74, 0.97);
    m_renderer->AddActor(m_partActor);

    // Optional support-contour batched wireframe actor
    m_supportPolyData->SetPoints(m_masterPoints);
    m_supportMapper->SetInputData(m_supportPolyData);
    m_supportMapper->ScalarVisibilityOff();
    m_supportActor->SetMapper(m_supportMapper);
    m_supportActor->GetProperty()->SetLighting(false);
    m_supportActor->GetProperty()->SetLineWidth(1.1f);
    m_supportActor->GetProperty()->SetColor(0.45, 0.56, 0.92);
    m_supportActor->GetProperty()->SetOpacity(0.55);
    m_renderer->AddActor(m_supportActor);

    // Active-layer highlight accent actor
    m_activeLayerPolyData->SetPoints(m_masterPoints);
    m_activeLayerMapper->SetInputData(m_activeLayerPolyData);
    m_activeLayerMapper->ScalarVisibilityOff();
    m_activeLayerActor->SetMapper(m_activeLayerMapper);
    m_activeLayerActor->GetProperty()->SetLighting(false);
    m_activeLayerActor->GetProperty()->SetLineWidth(3.2f);
    m_activeLayerActor->GetProperty()->SetColor(1.0, 0.74, 0.08);
    m_renderer->AddActor(m_activeLayerActor);

    // Z-Height Scalar Bar legend
    m_scalarBarActor->SetLookupTable(m_zLookupTable);
    m_scalarBarActor->SetTitle("Z (mm)");
    m_scalarBarActor->SetNumberOfLabels(5);
    m_scalarBarActor->SetWidth(0.075);
    m_scalarBarActor->SetHeight(0.42);
    m_scalarBarActor->SetPosition(0.90, 0.50);
    m_scalarBarActor->GetTitleTextProperty()->SetColor(0.88, 0.92, 0.96);
    m_scalarBarActor->GetTitleTextProperty()->SetFontSize(11);
    m_scalarBarActor->GetTitleTextProperty()->ShadowOff();
    m_scalarBarActor->GetLabelTextProperty()->SetColor(0.82, 0.87, 0.92);
    m_scalarBarActor->GetLabelTextProperty()->ShadowOff();
    m_scalarBarActor->SetVisibility(0);
    m_renderer->AddViewProp(m_scalarBarActor);

    // XYZ Orientation Triad in bottom-left corner
    auto axes = vtkSmartPointer<vtkAxesActor>::New();
    axes->SetTotalLength(1.0, 1.0, 1.0);
    axes->SetAxisLabels(true);
    m_axesWidget = vtkSmartPointer<vtkOrientationMarkerWidget>::New();
    m_axesWidget->SetOrientationMarker(axes);
    m_axesWidget->SetInteractor(interactor());
    m_axesWidget->SetViewport(0.01, 0.01, 0.20, 0.22);
    m_axesWidget->SetEnabled(1);
    m_axesWidget->InteractiveOff();

    updateColorModeVisuals();
    setCameraPreset(CameraPreset::Isometric);
}

LayerWireframeViewport::~LayerWireframeViewport() {
    if (interactor() && m_interactionObserver) {
        interactor()->RemoveObserver(m_interactionObserver);
    }
    if (m_axesWidget) {
        m_axesWidget->SetEnabled(0);
        m_axesWidget->SetInteractor(nullptr);
        m_axesWidget = nullptr;
    }
    if (m_renderer) {
        m_renderer->RemoveAllViewProps();
    }
}

void LayerWireframeViewport::buildColorLookupTable() {
    constexpr int kColors = 256;
    m_zLookupTable->SetNumberOfTableValues(kColors);
    m_zLookupTable->Build();

    // Clean industrial Blue -> Cyan -> Emerald -> Amber -> Coral Z-height ramp
    for (int i = 0; i < kColors; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(kColors - 1);
        double r = 0.0;
        double g = 0.0;
        double b = 0.0;
        if (t < 0.25) {
            const double u = t / 0.25;
            r = 0.16 * (1.0 - u) + 0.12 * u;
            g = 0.42 * (1.0 - u) + 0.78 * u;
            b = 0.92 * (1.0 - u) + 0.96 * u;
        } else if (t < 0.55) {
            const double u = (t - 0.25) / 0.30;
            r = 0.12 * (1.0 - u) + 0.22 * u;
            g = 0.78 * (1.0 - u) + 0.88 * u;
            b = 0.96 * (1.0 - u) + 0.52 * u;
        } else if (t < 0.82) {
            const double u = (t - 0.55) / 0.27;
            r = 0.22 * (1.0 - u) + 0.96 * u;
            g = 0.88 * (1.0 - u) + 0.76 * u;
            b = 0.52 * (1.0 - u) + 0.18 * u;
        } else {
            const double u = (t - 0.82) / 0.18;
            r = 0.96 * (1.0 - u) + 0.98 * u;
            g = 0.76 * (1.0 - u) + 0.36 * u;
            b = 0.18 * (1.0 - u) + 0.26 * u;
        }
        m_zLookupTable->SetTableValue(i, r, g, b, 1.0);
    }
    m_zLookupTable->SetTableRange(0.0, 1.0);
}

void LayerWireframeViewport::rebuildBuildPlateActors() {
    if (m_plateDiskActor) m_renderer->RemoveActor(m_plateDiskActor);
    if (m_plateGridActor) m_renderer->RemoveActor(m_plateGridActor);
    if (m_buildPlaneActor) m_renderer->RemoveActor(m_buildPlaneActor);

    const double R = std::max(20.0, m_plateRadiusMm);

    // Subtle Z = -0.05 mm circular build-plate base disk
    vtkNew<vtkDiskSource> baseDisk;
    baseDisk->SetInnerRadius(0.0);
    baseDisk->SetOuterRadius(R);
    baseDisk->SetRadialResolution(1);
    baseDisk->SetCircumferentialResolution(96);
    baseDisk->Update();

    auto baseMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    baseMapper->SetInputData(baseDisk->GetOutput());
    m_plateDiskActor = vtkSmartPointer<vtkActor>::New();
    m_plateDiskActor->SetMapper(baseMapper);
    m_plateDiskActor->SetPosition(0.0, 0.0, -0.05);
    m_plateDiskActor->GetProperty()->SetLighting(false);
    if (m_darkBackground) {
        m_plateDiskActor->GetProperty()->SetColor(0.14, 0.17, 0.22);
        m_plateDiskActor->GetProperty()->SetOpacity(0.45);
    } else {
        m_plateDiskActor->GetProperty()->SetColor(0.88, 0.91, 0.95);
        m_plateDiskActor->GetProperty()->SetOpacity(0.65);
    }
    m_plateDiskActor->SetPickable(0);
    m_renderer->AddActor(m_plateDiskActor);

    // Circular rim + 10 mm clipped grid lines at Z = 0
    vtkNew<vtkPoints> gridPts;
    vtkNew<vtkCellArray> gridLines;

    constexpr int kRingSegs = 120;
    vtkIdType ringIds[kRingSegs + 1];
    for (int i = 0; i <= kRingSegs; ++i) {
        const double ang = (2.0 * kPi * static_cast<double>(i)) / static_cast<double>(kRingSegs);
        ringIds[i] = gridPts->InsertNextPoint(R * std::cos(ang), R * std::sin(ang), 0.0);
    }
    gridLines->InsertNextCell(kRingSegs + 1, ringIds);

    const double stepMm = 10.0;
    const int steps = static_cast<int>(std::floor(R / stepMm));
    for (int k = -steps; k <= steps; ++k) {
        const double coord = static_cast<double>(k) * stepMm;
        const double span = std::sqrt(std::max(0.0, R * R - coord * coord));
        if (span < 1e-3) continue;

        const vtkIdType hx0 = gridPts->InsertNextPoint(-span, coord, 0.0);
        const vtkIdType hx1 = gridPts->InsertNextPoint(span, coord, 0.0);
        gridLines->InsertNextCell(2);
        gridLines->InsertCellPoint(hx0);
        gridLines->InsertCellPoint(hx1);

        const vtkIdType vy0 = gridPts->InsertNextPoint(coord, -span, 0.0);
        const vtkIdType vy1 = gridPts->InsertNextPoint(coord, span, 0.0);
        gridLines->InsertNextCell(2);
        gridLines->InsertCellPoint(vy0);
        gridLines->InsertCellPoint(vy1);
    }

    vtkNew<vtkPolyData> gridPoly;
    gridPoly->SetPoints(gridPts);
    gridPoly->SetLines(gridLines);

    auto gridMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    gridMapper->SetInputData(gridPoly);
    m_plateGridActor = vtkSmartPointer<vtkActor>::New();
    m_plateGridActor->SetMapper(gridMapper);
    m_plateGridActor->GetProperty()->SetLighting(false);
    m_plateGridActor->GetProperty()->SetLineWidth(1.1f);
    if (m_darkBackground) {
        m_plateGridActor->GetProperty()->SetColor(0.30, 0.36, 0.44);
        m_plateGridActor->GetProperty()->SetOpacity(0.65);
    } else {
        m_plateGridActor->GetProperty()->SetColor(0.55, 0.60, 0.68);
        m_plateGridActor->GetProperty()->SetOpacity(0.75);
    }
    m_plateGridActor->SetPickable(0);
    m_renderer->AddActor(m_plateGridActor);

    // Translucent active recoater / build-plane disc moving along Z during Animate 3D
    vtkNew<vtkDiskSource> recoaterDisk;
    recoaterDisk->SetInnerRadius(0.0);
    recoaterDisk->SetOuterRadius(R);
    recoaterDisk->SetRadialResolution(1);
    recoaterDisk->SetCircumferentialResolution(96);
    recoaterDisk->Update();

    auto planeMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    planeMapper->SetInputData(recoaterDisk->GetOutput());
    m_buildPlaneActor = vtkSmartPointer<vtkActor>::New();
    m_buildPlaneActor->SetMapper(planeMapper);
    m_buildPlaneActor->GetProperty()->SetLighting(false);
    m_buildPlaneActor->GetProperty()->SetColor(1.0, 0.74, 0.12);
    m_buildPlaneActor->GetProperty()->SetOpacity(0.08);
    m_buildPlaneActor->SetPickable(0);
    m_buildPlaneActor->SetVisibility(0);
    m_renderer->AddActor(m_buildPlaneActor);
}

void LayerWireframeViewport::setBuildPlateRadius(double radiusMm) {
    if (radiusMm > 10.0 && std::abs(radiusMm - m_plateRadiusMm) > 1e-3) {
        m_plateRadiusMm = radiusMm;
        rebuildBuildPlateActors();
        requestRender();
    }
}

void LayerWireframeViewport::setDarkBackground(bool dark) {
    m_darkBackground = dark;
    if (m_darkBackground) {
        m_renderer->SetBackground(0.08, 0.10, 0.13);
        m_renderer->SetBackground2(0.13, 0.16, 0.21);
        m_scalarBarActor->GetTitleTextProperty()->SetColor(0.88, 0.92, 0.96);
        m_scalarBarActor->GetLabelTextProperty()->SetColor(0.82, 0.87, 0.92);
    } else {
        m_renderer->SetBackground(0.93, 0.95, 0.98);
        m_renderer->SetBackground2(0.98, 0.99, 1.00);
        m_scalarBarActor->GetTitleTextProperty()->SetColor(0.12, 0.16, 0.22);
        m_scalarBarActor->GetLabelTextProperty()->SetColor(0.18, 0.22, 0.28);
    }
    rebuildBuildPlateActors();
    refreshDisplayedCells();
    requestRender();
}

void LayerWireframeViewport::clearWireframe() {
    m_layerSlices.clear();
    m_layerZHeights.clear();
    m_layerNumbers.clear();
    m_totalLoopCount = 0;
    m_totalVertexCount = 0;
    m_maxVisibleLayer = -1;
    m_highlightLayer = -1;

    m_masterPoints->Reset();
    m_partPolyData->Initialize();
    m_partPolyData->SetPoints(m_masterPoints);
    m_supportPolyData->Initialize();
    m_supportPolyData->SetPoints(m_masterPoints);
    m_activeLayerPolyData->Initialize();
    m_activeLayerPolyData->SetPoints(m_masterPoints);

    if (m_buildPlaneActor) m_buildPlaneActor->SetVisibility(0);
    if (m_scalarBarActor) m_scalarBarActor->SetVisibility(0);
    requestRender();
}

void LayerWireframeViewport::setWireframeLayers(const std::vector<Svg::WireframeLayer3D>& layers,
                                                double plateRadiusMm,
                                                bool fitCamera) {
    if (plateRadiusMm > 10.0 && std::abs(plateRadiusMm - m_plateRadiusMm) > 1e-3) {
        m_plateRadiusMm = plateRadiusMm;
        rebuildBuildPlateActors();
    }

    m_layerSlices.clear();
    m_layerZHeights.clear();
    m_layerNumbers.clear();
    m_masterPoints->Reset();
    m_masterPoints->SetDataTypeToFloat();

    m_totalLoopCount = 0;
    m_totalVertexCount = 0;

    // Pre-count total vertices so m_masterPoints allocates once cleanly
    vtkIdType totalPts = 0;
    for (const auto& wl : layers) {
        for (const auto& loop : wl.loops) {
            if (loop.points.size() >= 3) {
                totalPts += static_cast<vtkIdType>(loop.points.size() + 1);
            }
        }
    }
    m_masterPoints->Allocate(std::max<vtkIdType>(1, totalPts));

    m_layerSlices.resize(layers.size());
    m_layerZHeights.resize(layers.size(), 0.0);
    m_layerNumbers.resize(layers.size(), 0);

    m_zMinMm = layers.empty() ? 0.0 : layers.front().zHeightMm;
    m_zMaxMm = m_zMinMm;

    for (std::size_t li = 0; li < layers.size(); ++li) {
        const auto& wl = layers[li];
        m_layerZHeights[li] = wl.zHeightMm;
        m_layerNumbers[li] = wl.layerIndex;
        m_zMinMm = std::min(m_zMinMm, wl.zHeightMm);
        m_zMaxMm = std::max(m_zMaxMm, wl.zHeightMm);

        auto& sliceVec = m_layerSlices[li];
        sliceVec.reserve(wl.loops.size());

        for (const auto& loop : wl.loops) {
            if (loop.points.size() < 3) continue;

            LoopCellSlice slice;
            slice.firstPointId = m_masterPoints->GetNumberOfPoints();
            slice.pointCount = static_cast<vtkIdType>(loop.points.size() + 1);
            slice.layerNumber = wl.layerIndex;
            slice.zHeightMm = static_cast<float>(wl.zHeightMm);
            slice.isSupport = loop.isSupport;

            for (const Svg::Point2D& pt : loop.points) {
                m_masterPoints->InsertNextPoint(pt.x, pt.y, wl.zHeightMm);
            }
            // Append closing vertex back to loop.points.front()
            m_masterPoints->InsertNextPoint(loop.points.front().x, loop.points.front().y, wl.zHeightMm);

            sliceVec.push_back(slice);
            ++m_totalLoopCount;
            m_totalVertexCount += loop.points.size();
        }
    }

    const double lutMax = std::max(m_zMinMm + 0.05, m_zMaxMm);
    m_zLookupTable->SetTableRange(m_zMinMm, lutMax);
    m_partMapper->SetScalarRange(m_zMinMm, lutMax);

    m_maxVisibleLayer = -1; // Full stack visible initially
    if (m_highlightLayer < 0 || m_highlightLayer >= static_cast<int>(m_layerSlices.size())) {
        m_highlightLayer = m_layerSlices.empty() ? -1 : 0;
    }

    refreshDisplayedCells();
    updateColorModeVisuals();

    if (fitCamera) {
        fitAll();
    } else {
        requestRender();
    }
}

void LayerWireframeViewport::rescaleLayerZStep(double zStepMm) {
    if (m_layerSlices.empty() || zStepMm <= 0.0) return;

    m_zMinMm = 0.0;
    m_zMaxMm = 0.0;

    for (std::size_t li = 0; li < m_layerSlices.size(); ++li) {
        const double newZ = static_cast<double>(m_layerNumbers[li]) * zStepMm;
        m_layerZHeights[li] = newZ;
        if (li == 0) {
            m_zMinMm = newZ;
            m_zMaxMm = newZ;
        } else {
            m_zMinMm = std::min(m_zMinMm, newZ);
            m_zMaxMm = std::max(m_zMaxMm, newZ);
        }

        for (auto& slice : m_layerSlices[li]) {
            slice.zHeightMm = static_cast<float>(newZ);
            for (vtkIdType k = 0; k < slice.pointCount; ++k) {
                double pt[3] = {0.0, 0.0, 0.0};
                m_masterPoints->GetPoint(slice.firstPointId + k, pt);
                pt[2] = newZ;
                m_masterPoints->SetPoint(slice.firstPointId + k, pt);
            }
        }
    }
    m_masterPoints->Modified();

    const double lutMax = std::max(m_zMinMm + 0.05, m_zMaxMm);
    m_zLookupTable->SetTableRange(m_zMinMm, lutMax);
    m_partMapper->SetScalarRange(m_zMinMm, lutMax);

    refreshDisplayedCells();
    requestRender();
}

void LayerWireframeViewport::setLayerVisibilityState(int maxVisibleLayer, int highlightLayer) {
    if (m_maxVisibleLayer == maxVisibleLayer && m_highlightLayer == highlightLayer) {
        return;
    }
    m_maxVisibleLayer = maxVisibleLayer;
    m_highlightLayer = highlightLayer;
    refreshDisplayedCells();
    requestRender();
}

void LayerWireframeViewport::refreshDisplayedCells() {
    auto partLines = vtkSmartPointer<vtkCellArray>::New();
    auto partZScalars = vtkSmartPointer<vtkFloatArray>::New();
    partZScalars->SetName("ZHeight");

    auto supportLines = vtkSmartPointer<vtkCellArray>::New();
    auto activeLines = vtkSmartPointer<vtkCellArray>::New();

    if (!m_layerSlices.empty()) {
        const int lastIdx = (m_maxVisibleLayer < 0)
                                ? (static_cast<int>(m_layerSlices.size()) - 1)
                                : std::min(m_maxVisibleLayer, static_cast<int>(m_layerSlices.size()) - 1);

        for (int li = 0; li <= lastIdx; ++li) {
            for (const LoopCellSlice& slice : m_layerSlices[static_cast<std::size_t>(li)]) {
                if (slice.pointCount < 2) continue;
                if (slice.isSupport) {
                    supportLines->InsertNextCell(slice.pointCount);
                    for (vtkIdType k = 0; k < slice.pointCount; ++k) {
                        supportLines->InsertCellPoint(slice.firstPointId + k);
                    }
                } else {
                    partLines->InsertNextCell(slice.pointCount);
                    for (vtkIdType k = 0; k < slice.pointCount; ++k) {
                        partLines->InsertCellPoint(slice.firstPointId + k);
                    }
                    partZScalars->InsertNextValue(slice.zHeightMm);
                }
            }
        }

        if (m_highlightLayer >= 0 && m_highlightLayer < static_cast<int>(m_layerSlices.size())) {
            for (const LoopCellSlice& slice : m_layerSlices[static_cast<std::size_t>(m_highlightLayer)]) {
                if (slice.pointCount < 2) continue;
                activeLines->InsertNextCell(slice.pointCount);
                for (vtkIdType k = 0; k < slice.pointCount; ++k) {
                    activeLines->InsertCellPoint(slice.firstPointId + k);
                }
            }
        }
    }

    m_partPolyData->SetPoints(m_masterPoints);
    m_partPolyData->SetLines(partLines);
    m_partPolyData->GetCellData()->SetScalars(partZScalars);
    m_partPolyData->Modified();

    m_supportPolyData->SetPoints(m_masterPoints);
    m_supportPolyData->SetLines(supportLines);
    m_supportPolyData->Modified();

    m_activeLayerPolyData->SetPoints(m_masterPoints);
    m_activeLayerPolyData->SetLines(activeLines);
    m_activeLayerPolyData->Modified();

    if (m_buildPlaneActor) {
        if (m_showBuildPlane &&
            m_highlightLayer >= 0 &&
            m_highlightLayer < static_cast<int>(m_layerZHeights.size()) &&
            m_totalLoopCount > 0) {
            m_buildPlaneActor->SetPosition(0.0, 0.0, m_layerZHeights[static_cast<std::size_t>(m_highlightLayer)]);
            m_buildPlaneActor->SetVisibility(1);
        } else {
            m_buildPlaneActor->SetVisibility(0);
        }
    }
}

void LayerWireframeViewport::setColorMode(ColorMode mode) {
    if (m_colorMode == mode) return;
    m_colorMode = mode;
    updateColorModeVisuals();
    requestRender();
}

void LayerWireframeViewport::updateColorModeVisuals() {
    if (m_colorMode == ColorMode::ZHeightGradient) {
        m_partMapper->ScalarVisibilityOn();
        m_scalarBarActor->SetVisibility(hasWireframe() ? 1 : 0);
    } else {
        m_partMapper->ScalarVisibilityOff();
        m_partActor->GetProperty()->SetColor(m_darkBackground ? 0.22 : 0.05,
                                             m_darkBackground ? 0.74 : 0.45,
                                             m_darkBackground ? 0.97 : 0.78);
        m_scalarBarActor->SetVisibility(0);
    }
}

void LayerWireframeViewport::setShowBuildPlane(bool show) {
    m_showBuildPlane = show;
    refreshDisplayedCells();
    requestRender();
}

void LayerWireframeViewport::setCameraPreset(CameraPreset preset) {
    vtkCamera* cam = m_renderer->GetActiveCamera();
    if (!cam) return;

    double cx = 0.0;
    double cy = 0.0;
    double cz = 0.5 * m_zMaxMm;
    double dist = std::max(m_plateRadiusMm * 2.4, m_zMaxMm * 2.2);

    if (hasWireframe() && m_masterPoints->GetNumberOfPoints() > 0) {
        double b[6] = {0, 0, 0, 0, 0, 0};
        m_masterPoints->GetBounds(b);
        cx = 0.5 * (b[0] + b[1]);
        cy = 0.5 * (b[2] + b[3]);
        cz = 0.5 * (b[4] + b[5]);
        const double span = std::max({b[1] - b[0], b[3] - b[2], b[5] - b[4], 25.0});
        dist = span * 2.35;
    }

    cam->SetFocalPoint(cx, cy, cz);
    switch (preset) {
        case CameraPreset::Isometric:
            cam->SetPosition(cx + dist * 0.62, cy - dist * 0.68, cz + dist * 0.52);
            cam->SetViewUp(0.0, 0.0, 1.0);
            break;
        case CameraPreset::Top:
            cam->SetPosition(cx, cy, cz + dist);
            cam->SetViewUp(0.0, 1.0, 0.0);
            break;
        case CameraPreset::Front:
            cam->SetPosition(cx, cy - dist, cz);
            cam->SetViewUp(0.0, 0.0, 1.0);
            break;
        case CameraPreset::Back:
            cam->SetPosition(cx, cy + dist, cz);
            cam->SetViewUp(0.0, 0.0, 1.0);
            break;
        case CameraPreset::Left:
            cam->SetPosition(cx - dist, cy, cz);
            cam->SetViewUp(0.0, 0.0, 1.0);
            break;
        case CameraPreset::Right:
            cam->SetPosition(cx + dist, cy, cz);
            cam->SetViewUp(0.0, 0.0, 1.0);
            break;
    }
    m_renderer->ResetCameraClippingRange();
    requestRender();
}

void LayerWireframeViewport::fitAll() {
    setCameraPreset(CameraPreset::Isometric);
}

void LayerWireframeViewport::orbitAzimuth(double deltaDegrees) {
    vtkCamera* cam = m_renderer->GetActiveCamera();
    if (!cam) return;
    cam->Azimuth(deltaDegrees);
    cam->OrthogonalizeViewUp();
    m_renderer->ResetCameraClippingRange();
    requestRender();
}

void LayerWireframeViewport::requestRender() {
    if (renderWindow()) {
        renderWindow()->Render();
    }
}

} // namespace Infrastructure
} // namespace MarcSLM
