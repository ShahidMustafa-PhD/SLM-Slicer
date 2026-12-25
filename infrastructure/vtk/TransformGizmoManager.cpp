#include "TransformGizmoManager.hpp"
#include "../../core/scene/TransformMath.hpp"

#include <vtkAppendPolyData.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkConeSource.h>
#include <vtkCylinderSource.h>
#include <vtkLine.h>
#include <vtkPoints.h>
#include <vtkPolyDataMapper.h>
#include <vtkPolygon.h>
#include <vtkProperty.h>
#include <vtkSphereSource.h>
#include <vtkTextProperty.h>
#include <vtkTransform.h>
#include <vtkTransformPolyDataFilter.h>
#include <vtkTubeFilter.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace MarcSLM {
namespace Infrastructure {

namespace {

// Helper to create an axis arrow (shaft + cone) pointing along +X, +Y, or +Z in unit gizmo space [0..1]
vtkSmartPointer<vtkPolyData> createArrowGeometry(int axisIndex, double shaftRadius, double coneRadius) {
    auto shaft = vtkSmartPointer<vtkCylinderSource>::New();
    shaft->SetResolution(24);
    shaft->SetRadius(shaftRadius);
    shaft->SetHeight(0.78);
    shaft->CappingOn();

    // vtkCylinderSource is centered at origin along Y; move to [0, 0.78] along target axis
    auto shaftXf = vtkSmartPointer<vtkTransform>::New();
    if (axisIndex == 0) {
        shaftXf->Translate(0.39, 0.0, 0.0);
        shaftXf->RotateZ(-90.0);
    } else if (axisIndex == 1) {
        shaftXf->Translate(0.0, 0.39, 0.0);
    } else {
        shaftXf->Translate(0.0, 0.0, 0.39);
        shaftXf->RotateX(90.0);
    }
    auto shaftFilter = vtkSmartPointer<vtkTransformPolyDataFilter>::New();
    shaftFilter->SetInputConnection(shaft->GetOutputPort());
    shaftFilter->SetTransform(shaftXf);

    auto cone = vtkSmartPointer<vtkConeSource>::New();
    cone->SetResolution(28);
    cone->SetRadius(coneRadius);
    cone->SetHeight(0.24);
    cone->CappingOn();

    // vtkConeSource points along +X centered at origin
    auto coneXf = vtkSmartPointer<vtkTransform>::New();
    if (axisIndex == 0) {
        coneXf->Translate(0.90, 0.0, 0.0);
    } else if (axisIndex == 1) {
        coneXf->Translate(0.0, 0.90, 0.0);
        coneXf->RotateZ(90.0);
    } else {
        coneXf->Translate(0.0, 0.0, 0.90);
        coneXf->RotateY(-90.0);
    }
    auto coneFilter = vtkSmartPointer<vtkTransformPolyDataFilter>::New();
    coneFilter->SetInputConnection(cone->GetOutputPort());
    coneFilter->SetTransform(coneXf);

    auto append = vtkSmartPointer<vtkAppendPolyData>::New();
    append->AddInputConnection(shaftFilter->GetOutputPort());
    append->AddInputConnection(coneFilter->GetOutputPort());
    append->Update();

    auto out = vtkSmartPointer<vtkPolyData>::New();
    out->DeepCopy(append->GetOutput());
    return out;
}

// Helper to create an XY plane handle quad + center sphere
vtkSmartPointer<vtkPolyData> createXYQuadGeometry(double minCoord, double maxCoord, double centerSphereRadius) {
    auto quadPoly = vtkSmartPointer<vtkPolyData>::New();
    auto pts = vtkSmartPointer<vtkPoints>::New();
    pts->InsertNextPoint(minCoord, minCoord, 0.0);
    pts->InsertNextPoint(maxCoord, minCoord, 0.0);
    pts->InsertNextPoint(maxCoord, maxCoord, 0.0);
    pts->InsertNextPoint(minCoord, maxCoord, 0.0);

    auto cells = vtkSmartPointer<vtkCellArray>::New();
    vtkIdType tri1[3] = {0, 1, 2};
    vtkIdType tri2[3] = {0, 2, 3};
    cells->InsertNextCell(3, tri1);
    cells->InsertNextCell(3, tri2);

    quadPoly->SetPoints(pts);
    quadPoly->SetPolys(cells);

    auto sphere = vtkSmartPointer<vtkSphereSource>::New();
    sphere->SetRadius(centerSphereRadius);
    sphere->SetThetaResolution(20);
    sphere->SetPhiResolution(20);

    auto append = vtkSmartPointer<vtkAppendPolyData>::New();
    append->AddInputData(quadPoly);
    append->AddInputConnection(sphere->GetOutputPort());
    append->Update();

    auto out = vtkSmartPointer<vtkPolyData>::New();
    out->DeepCopy(append->GetOutput());
    return out;
}

// Helper to create a smooth closed 3D rotation ring tube of radius 1.0 orthogonal to axisIndex (0=X, 1=Y, 2=Z)
vtkSmartPointer<vtkPolyData> createRingTubeGeometry(int axisIndex, double tubeRadius, int segments = 96) {
    auto pts = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    lines->InsertNextCell(segments + 1);
    for (int i = 0; i < segments; ++i) {
        const double ang = (2.0 * Scene::TransformMath::kPi * i) / segments;
        const double c = std::cos(ang);
        const double s = std::sin(ang);
        if (axisIndex == 0) {
            pts->InsertNextPoint(0.0, c, s);
        } else if (axisIndex == 1) {
            pts->InsertNextPoint(s, 0.0, c);
        } else {
            pts->InsertNextPoint(c, s, 0.0);
        }
        lines->InsertCellPoint(i);
    }
    lines->InsertCellPoint(0);

    auto polyLine = vtkSmartPointer<vtkPolyData>::New();
    polyLine->SetPoints(pts);
    polyLine->SetLines(lines);

    auto tube = vtkSmartPointer<vtkTubeFilter>::New();
    tube->SetInputData(polyLine);
    tube->SetRadius(tubeRadius);
    tube->SetNumberOfSides(14);
    tube->CappingOff();
    tube->Update();

    auto out = vtkSmartPointer<vtkPolyData>::New();
    out->DeepCopy(tube->GetOutput());
    return out;
}

// Helper to create 15-degree snap tick marks along the inside of a rotation wheel
vtkSmartPointer<vtkPolyData> createRingTicksGeometry(int axisIndex) {
    auto pts = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    for (int deg = 0; deg < 360; deg += 15) {
        const double ang = Scene::TransformMath::degToRad(static_cast<double>(deg));
        const double c = std::cos(ang);
        const double s = std::sin(ang);
        const double rInner = (deg % 45 == 0) ? 0.87 : 0.92;
        const double rOuter = 0.98;

        auto insertPt = [&](double r) -> vtkIdType {
            if (axisIndex == 0) return pts->InsertNextPoint(0.0, r * c, r * s);
            if (axisIndex == 1) return pts->InsertNextPoint(r * s, 0.0, r * c);
            return pts->InsertNextPoint(r * c, r * s, 0.0);
        };

        const vtkIdType p0 = insertPt(rInner);
        const vtkIdType p1 = insertPt(rOuter);
        vtkIdType seg[2] = {p0, p1};
        lines->InsertNextCell(2, seg);
    }

    auto out = vtkSmartPointer<vtkPolyData>::New();
    out->SetPoints(pts);
    out->SetLines(lines);
    return out;
}

vtkSmartPointer<vtkActor> makeActor(vtkPolyData* poly,
                                    const Scene::Vec3& color,
                                    double opacity,
                                    bool pickable,
                                    bool flatShading = false) {
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(poly);

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(color[0], color[1], color[2]);
    actor->GetProperty()->SetOpacity(opacity);
    if (flatShading) {
        actor->GetProperty()->SetAmbient(0.85);
        actor->GetProperty()->SetDiffuse(0.25);
        actor->GetProperty()->SetSpecular(0.0);
    } else {
        actor->GetProperty()->SetAmbient(0.45);
        actor->GetProperty()->SetDiffuse(0.65);
        actor->GetProperty()->SetSpecular(0.25);
        actor->GetProperty()->SetSpecularPower(20.0);
    }
    actor->SetPickable(pickable ? 1 : 0);
    return actor;
}

} // namespace

TransformGizmoManager::TransformGizmoManager(vtkRenderer* overlayRenderer)
    : m_overlayRenderer(overlayRenderer)
    , m_gizmoMatrix(vtkSmartPointer<vtkMatrix4x4>::New())
{
    m_gizmoMatrix->Identity();
    buildTranslateActors();
    buildRotateActors();
    buildFeedbackActors();
    syncTransformMatrices();
    syncActorVisibility();
}

TransformGizmoManager::~TransformGizmoManager() {
    if (!m_overlayRenderer) {
        return;
    }
    for (const auto& h : m_translateHandles) {
        m_overlayRenderer->RemoveActor(h.visualActor);
        m_overlayRenderer->RemoveActor(h.pickProxyActor);
    }
    for (const auto& h : m_rotateHandles) {
        m_overlayRenderer->RemoveActor(h.visualActor);
        m_overlayRenderer->RemoveActor(h.pickProxyActor);
    }
    m_overlayRenderer->RemoveActor(m_rotateTickRingX);
    m_overlayRenderer->RemoveActor(m_rotateTickRingY);
    m_overlayRenderer->RemoveActor(m_rotateTickRingZ);
    m_overlayRenderer->RemoveActor(m_sweepSectorActor);
    m_overlayRenderer->RemoveActor(m_sweepLinesActor);
    m_overlayRenderer->RemoveViewProp(m_hudTextActor);
}

void TransformGizmoManager::buildTranslateActors() {
    const std::array<std::pair<GizmoHandle, Scene::Vec3>, 3> axes = {{
        {GizmoHandle::TranslateX, {0.91, 0.30, 0.24}}, // Red X
        {GizmoHandle::TranslateY, {0.18, 0.80, 0.44}}, // Green Y
        {GizmoHandle::TranslateZ, {0.20, 0.60, 0.86}}  // Blue Z
    }};

    for (int i = 0; i < 3; ++i) {
        auto visGeo = createArrowGeometry(i, 0.024, 0.072);
        auto pickGeo = createArrowGeometry(i, 0.075, 0.13);

        HandleVisual hv;
        hv.handle = axes[i].first;
        hv.baseColor = axes[i].second;
        hv.baseOpacity = 0.96;
        hv.visualActor = makeActor(visGeo, hv.baseColor, hv.baseOpacity, false);
        // Near-invisible proxy actor (opacity > 0 so VTK cell picker visits it)
        hv.pickProxyActor = makeActor(pickGeo, hv.baseColor, 0.005, true, true);

        if (m_overlayRenderer) {
            m_overlayRenderer->AddActor(hv.visualActor);
            m_overlayRenderer->AddActor(hv.pickProxyActor);
        }
        m_translateHandles.push_back(hv);
    }

    // XY Build-Plate Plane Quad + Center Sphere
    auto visQuad = createXYQuadGeometry(0.18, 0.44, 0.065);
    auto pickQuad = createXYQuadGeometry(0.14, 0.48, 0.095);

    HandleVisual xyHv;
    xyHv.handle = GizmoHandle::TranslateXY;
    xyHv.baseColor = {0.95, 0.77, 0.06}; // Amber/Gold XY handle
    xyHv.baseOpacity = 0.55;
    xyHv.visualActor = makeActor(visQuad, xyHv.baseColor, xyHv.baseOpacity, false, true);
    xyHv.pickProxyActor = makeActor(pickQuad, xyHv.baseColor, 0.005, true, true);

    if (m_overlayRenderer) {
        m_overlayRenderer->AddActor(xyHv.visualActor);
        m_overlayRenderer->AddActor(xyHv.pickProxyActor);
    }
    m_translateHandles.push_back(xyHv);
}

void TransformGizmoManager::buildRotateActors() {
    const std::array<std::pair<GizmoHandle, Scene::Vec3>, 3> rings = {{
        {GizmoHandle::RotateX, {0.91, 0.30, 0.24}}, // Red X wheel (YZ plane)
        {GizmoHandle::RotateY, {0.18, 0.80, 0.44}}, // Green Y wheel (XZ plane)
        {GizmoHandle::RotateZ, {0.20, 0.60, 0.86}}  // Blue Z wheel (XY plane)
    }};

    for (int i = 0; i < 3; ++i) {
        auto visGeo = createRingTubeGeometry(i, 0.020, 96);
        auto pickGeo = createRingTubeGeometry(i, 0.075, 64);

        HandleVisual hv;
        hv.handle = rings[i].first;
        hv.baseColor = rings[i].second;
        hv.baseOpacity = 0.94;
        hv.visualActor = makeActor(visGeo, hv.baseColor, hv.baseOpacity, false);
        hv.pickProxyActor = makeActor(pickGeo, hv.baseColor, 0.005, true, true);

        if (m_overlayRenderer) {
            m_overlayRenderer->AddActor(hv.visualActor);
            m_overlayRenderer->AddActor(hv.pickProxyActor);
        }
        m_rotateHandles.push_back(hv);
    }

    m_rotateTickRingX = makeActor(createRingTicksGeometry(0), {0.91, 0.30, 0.24}, 0.65, false, true);
    m_rotateTickRingY = makeActor(createRingTicksGeometry(1), {0.18, 0.80, 0.44}, 0.65, false, true);
    m_rotateTickRingZ = makeActor(createRingTicksGeometry(2), {0.20, 0.60, 0.86}, 0.65, false, true);
    m_rotateTickRingX->GetProperty()->SetLineWidth(1.5f);
    m_rotateTickRingY->GetProperty()->SetLineWidth(1.5f);
    m_rotateTickRingZ->GetProperty()->SetLineWidth(1.5f);

    if (m_overlayRenderer) {
        m_overlayRenderer->AddActor(m_rotateTickRingX);
        m_overlayRenderer->AddActor(m_rotateTickRingY);
        m_overlayRenderer->AddActor(m_rotateTickRingZ);
    }
}

void TransformGizmoManager::buildFeedbackActors() {
    m_sweepSectorPoly = vtkSmartPointer<vtkPolyData>::New();
    m_sweepSectorActor = makeActor(m_sweepSectorPoly, {1.0, 0.85, 0.20}, 0.32, false, true);
    m_sweepSectorActor->VisibilityOff();

    m_sweepLinesPoly = vtkSmartPointer<vtkPolyData>::New();
    m_sweepLinesActor = makeActor(m_sweepLinesPoly, {1.0, 0.95, 0.40}, 0.95, false, true);
    m_sweepLinesActor->GetProperty()->SetLineWidth(2.5f);
    m_sweepLinesActor->VisibilityOff();

    m_hudTextActor = vtkSmartPointer<vtkTextActor>::New();
    m_hudTextActor->SetInput("");
    m_hudTextActor->GetPositionCoordinate()->SetCoordinateSystemToNormalizedViewport();
    m_hudTextActor->SetPosition(0.50, 0.93);
    vtkTextProperty* tp = m_hudTextActor->GetTextProperty();
    tp->SetFontFamilyToCourier();
    tp->SetFontSize(15);
    tp->BoldOn();
    tp->SetColor(0.12, 0.18, 0.24);
    tp->SetBackgroundColor(1.0, 0.96, 0.82);
    tp->SetBackgroundOpacity(0.92);
    tp->SetJustificationToCentered();
    tp->SetVerticalJustificationToTop();
    m_hudTextActor->VisibilityOff();

    if (m_overlayRenderer) {
        m_overlayRenderer->AddActor(m_sweepSectorActor);
        m_overlayRenderer->AddActor(m_sweepLinesActor);
        m_overlayRenderer->AddViewProp(m_hudTextActor);
    }
}

void TransformGizmoManager::setMode(GizmoMode mode) {
    if (m_mode == mode) {
        return;
    }
    m_mode = mode;
    m_hoveredHandle = GizmoHandle::None;
    clearDragFeedback();
    if (m_mode == GizmoMode::LayFlat) {
        setHudBannerText("LAY FLAT MODE: Click any face on a model to align flat onto build plate (ESC to exit)");
    } else {
        setHudBannerText("");
    }
    applyHighlightColors();
    syncActorVisibility();
}

void TransformGizmoManager::setVisible(bool visible) {
    if (m_visible == visible) {
        return;
    }
    m_visible = visible;
    if (!m_visible) {
        m_hoveredHandle = GizmoHandle::None;
        clearDragFeedback();
    }
    syncActorVisibility();
}

void TransformGizmoManager::setCenter(const Scene::Vec3& worldCenter) {
    m_center = worldCenter;
    updateScreenScale();
}

void TransformGizmoManager::updateScreenScale() {
    if (m_overlayRenderer && m_overlayRenderer->GetActiveCamera()) {
        vtkCamera* cam = m_overlayRenderer->GetActiveCamera();
        if (cam->GetParallelProjection()) {
            m_worldScale = std::clamp(cam->GetParallelScale() * 0.34, 4.0, 300.0);
        } else {
            double camPos[3];
            cam->GetPosition(camPos);
            const double dx = camPos[0] - m_center[0];
            const double dy = camPos[1] - m_center[1];
            const double dz = camPos[2] - m_center[2];
            const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            const double halfFovRad = Scene::TransformMath::degToRad(cam->GetViewAngle() * 0.5);
            m_worldScale = std::clamp(dist * std::tan(halfFovRad) * 0.28, 4.0, 300.0);
        }
    }
    syncTransformMatrices();
}

void TransformGizmoManager::syncTransformMatrices() {
    m_gizmoMatrix->Identity();
    m_gizmoMatrix->SetElement(0, 0, m_worldScale);
    m_gizmoMatrix->SetElement(1, 1, m_worldScale);
    m_gizmoMatrix->SetElement(2, 2, m_worldScale);
    m_gizmoMatrix->SetElement(0, 3, m_center[0]);
    m_gizmoMatrix->SetElement(1, 3, m_center[1]);
    m_gizmoMatrix->SetElement(2, 3, m_center[2]);

    for (auto& h : m_translateHandles) {
        h.visualActor->SetUserMatrix(m_gizmoMatrix);
        h.pickProxyActor->SetUserMatrix(m_gizmoMatrix);
    }
    for (auto& h : m_rotateHandles) {
        h.visualActor->SetUserMatrix(m_gizmoMatrix);
        h.pickProxyActor->SetUserMatrix(m_gizmoMatrix);
    }
    m_rotateTickRingX->SetUserMatrix(m_gizmoMatrix);
    m_rotateTickRingY->SetUserMatrix(m_gizmoMatrix);
    m_rotateTickRingZ->SetUserMatrix(m_gizmoMatrix);
}

void TransformGizmoManager::syncActorVisibility() {
    const bool showTranslate = m_visible && (m_mode == GizmoMode::Translate);
    const bool showRotate = m_visible && (m_mode == GizmoMode::Rotate);

    for (auto& h : m_translateHandles) {
        h.visualActor->SetVisibility(showTranslate ? 1 : 0);
        h.pickProxyActor->SetVisibility(showTranslate ? 1 : 0);
    }
    for (auto& h : m_rotateHandles) {
        h.visualActor->SetVisibility(showRotate ? 1 : 0);
        h.pickProxyActor->SetVisibility(showRotate ? 1 : 0);
    }
    m_rotateTickRingX->SetVisibility(showRotate ? 1 : 0);
    m_rotateTickRingY->SetVisibility(showRotate ? 1 : 0);
    m_rotateTickRingZ->SetVisibility(showRotate ? 1 : 0);
}

GizmoHandle TransformGizmoManager::handleForPickedActor(vtkActor* actor) const {
    if (!actor || !m_visible) {
        return GizmoHandle::None;
    }
    if (m_mode == GizmoMode::Translate) {
        for (const auto& h : m_translateHandles) {
            if (h.pickProxyActor == actor || h.visualActor == actor) {
                return h.handle;
            }
        }
    } else if (m_mode == GizmoMode::Rotate) {
        for (const auto& h : m_rotateHandles) {
            if (h.pickProxyActor == actor || h.visualActor == actor) {
                return h.handle;
            }
        }
    }
    return GizmoHandle::None;
}

Scene::Vec3 TransformGizmoManager::axisForHandle(GizmoHandle handle) noexcept {
    switch (handle) {
    case GizmoHandle::TranslateX:
    case GizmoHandle::RotateX:
        return {1.0, 0.0, 0.0};
    case GizmoHandle::TranslateY:
    case GizmoHandle::RotateY:
        return {0.0, 1.0, 0.0};
    case GizmoHandle::TranslateZ:
    case GizmoHandle::RotateZ:
    case GizmoHandle::TranslateXY:
        return {0.0, 0.0, 1.0};
    default:
        return {0.0, 0.0, 0.0};
    }
}

void TransformGizmoManager::setHoveredHandle(GizmoHandle handle) {
    if (m_hoveredHandle == handle) {
        return;
    }
    m_hoveredHandle = handle;
    applyHighlightColors();
}

void TransformGizmoManager::applyHighlightColors() {
    auto updateGroup = [&](std::vector<HandleVisual>& group) {
        for (auto& h : group) {
            if (h.handle == m_hoveredHandle) {
                h.visualActor->GetProperty()->SetColor(1.0, 0.92, 0.22); // High-contrast hover gold
                h.visualActor->GetProperty()->SetOpacity(1.0);
            } else {
                h.visualActor->GetProperty()->SetColor(h.baseColor[0], h.baseColor[1], h.baseColor[2]);
                h.visualActor->GetProperty()->SetOpacity(h.baseOpacity);
            }
        }
    };
    updateGroup(m_translateHandles);
    updateGroup(m_rotateHandles);
}

void TransformGizmoManager::updateRotationFeedback(GizmoHandle handle,
                                                   const Scene::Vec3& startDirUnit,
                                                   double deltaAngleRad,
                                                   bool snapped) {
    const Scene::Vec3 axis = axisForHandle(handle);
    const Scene::Vec3 u = Scene::TransformMath::normalize(startDirUnit);
    const Scene::Vec3 v = Scene::TransformMath::normalize(Scene::TransformMath::cross(axis, u));
    const double R = m_worldScale;

    // Build angular sweep sector fan in world coordinates
    constexpr int steps = 48;
    auto pts = vtkSmartPointer<vtkPoints>::New();
    auto tris = vtkSmartPointer<vtkCellArray>::New();
    pts->InsertNextPoint(m_center[0], m_center[1], m_center[2]);

    for (int i = 0; i <= steps; ++i) {
        const double ang = (deltaAngleRad * i) / steps;
        const double ca = std::cos(ang);
        const double sa = std::sin(ang);
        const double px = m_center[0] + R * (ca * u[0] + sa * v[0]);
        const double py = m_center[1] + R * (ca * u[1] + sa * v[1]);
        const double pz = m_center[2] + R * (ca * u[2] + sa * v[2]);
        pts->InsertNextPoint(px, py, pz);
    }

    for (int i = 1; i <= steps; ++i) {
        vtkIdType tri[3] = {0, i, i + 1};
        tris->InsertNextCell(3, tri);
    }
    m_sweepSectorPoly->SetPoints(pts);
    m_sweepSectorPoly->SetPolys(tris);
    m_sweepSectorPoly->Modified();
    m_sweepSectorActor->VisibilityOn();

    // Start & current radius indicator lines
    auto linePts = vtkSmartPointer<vtkPoints>::New();
    auto lineCells = vtkSmartPointer<vtkCellArray>::New();
    linePts->InsertNextPoint(m_center[0], m_center[1], m_center[2]);
    linePts->InsertNextPoint(m_center[0] + R * u[0], m_center[1] + R * u[1], m_center[2] + R * u[2]);
    const double ca = std::cos(deltaAngleRad), sa = std::sin(deltaAngleRad);
    linePts->InsertNextPoint(m_center[0] + R * (ca * u[0] + sa * v[0]),
                             m_center[1] + R * (ca * u[1] + sa * v[1]),
                             m_center[2] + R * (ca * u[2] + sa * v[2]));
    vtkIdType l1[2] = {0, 1};
    vtkIdType l2[2] = {0, 2};
    lineCells->InsertNextCell(2, l1);
    lineCells->InsertNextCell(2, l2);
    m_sweepLinesPoly->SetPoints(linePts);
    m_sweepLinesPoly->SetLines(lineCells);
    m_sweepLinesPoly->Modified();
    m_sweepLinesActor->VisibilityOn();

    const char* axisName = (handle == GizmoHandle::RotateX) ? "X (Roll)"
                         : (handle == GizmoHandle::RotateY) ? "Y (Pitch)" : "Z (Yaw)";
    char buf[128];
    std::snprintf(buf, sizeof(buf), " Rotate %s: %+.1f deg %s ",
                  axisName,
                  Scene::TransformMath::radToDeg(deltaAngleRad),
                  snapped ? "[SNAP 15 deg]" : "[Fine]");
    m_hudTextActor->SetInput(buf);
    m_hudTextActor->VisibilityOn();
}

void TransformGizmoManager::updateTranslationFeedback(GizmoHandle handle, const Scene::Vec3& deltaMm) {
    char buf[128];
    if (handle == GizmoHandle::TranslateXY) {
        std::snprintf(buf, sizeof(buf), " Move XY: dX = %+.2f mm, dY = %+.2f mm ", deltaMm[0], deltaMm[1]);
    } else {
        const char* axisName = (handle == GizmoHandle::TranslateX) ? "X"
                             : (handle == GizmoHandle::TranslateY) ? "Y" : "Z";
        const double val = (handle == GizmoHandle::TranslateX) ? deltaMm[0]
                         : (handle == GizmoHandle::TranslateY) ? deltaMm[1] : deltaMm[2];
        std::snprintf(buf, sizeof(buf), " Move %s: %+.2f mm ", axisName, val);
    }
    m_hudTextActor->SetInput(buf);
    m_hudTextActor->VisibilityOn();
}

void TransformGizmoManager::clearDragFeedback() {
    m_sweepSectorActor->VisibilityOff();
    m_sweepLinesActor->VisibilityOff();
    if (m_persistentBanner.empty()) {
        m_hudTextActor->VisibilityOff();
    } else {
        m_hudTextActor->SetInput(m_persistentBanner.c_str());
        m_hudTextActor->VisibilityOn();
    }
}

void TransformGizmoManager::setHudBannerText(const std::string& text) {
    m_persistentBanner = text;
    if (m_persistentBanner.empty()) {
        m_hudTextActor->VisibilityOff();
    } else {
        m_hudTextActor->SetInput(m_persistentBanner.c_str());
        m_hudTextActor->VisibilityOn();
    }
}

} // namespace Infrastructure
} // namespace MarcSLM

