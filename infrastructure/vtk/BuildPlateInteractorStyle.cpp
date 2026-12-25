#include "BuildPlateInteractorStyle.hpp"
#include "../../core/scene/TransformMath.hpp"

#include <vtkCamera.h>
#include <vtkCell.h>
#include <vtkObjectFactory.h>
#include <vtkPolyData.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkTriangle.h>

#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_set>

namespace MarcSLM {
namespace Infrastructure {

vtkStandardNewMacro(BuildPlateInteractorStyle);

BuildPlateInteractorStyle::BuildPlateInteractorStyle()
    : m_gizmoPicker(vtkSmartPointer<vtkCellPicker>::New())
    , m_scenePicker(vtkSmartPointer<vtkCellPicker>::New())
{
    m_gizmoPicker->SetTolerance(0.008);
    m_scenePicker->SetTolerance(0.001);
}

void BuildPlateInteractorStyle::configure(Scene::BuildPlateScene* scene,
                                          vtkRenderer* sceneRenderer,
                                          vtkRenderer* gizmoRenderer,
                                          TransformGizmoManager* gizmoManager) {
    m_scene = scene;
    m_sceneRenderer = sceneRenderer;
    m_gizmoRenderer = gizmoRenderer;
    m_gizmoManager = gizmoManager;
    this->SetDefaultRenderer(sceneRenderer);
}

void BuildPlateInteractorStyle::cancelActiveInteraction() {
    if (m_state == State::DragTranslate || m_state == State::DragRotate) {
        // Revert uncommitted live transforms back to drag start
        if (m_scene && !m_dragInitialParts.empty()) {
            std::vector<std::pair<Scene::PartId, Scene::PartTransform>> revert;
            revert.reserve(m_dragInitialParts.size());
            for (const auto& item : m_dragInitialParts) {
                revert.emplace_back(item.id, item.initialTransform);
            }
            m_scene->setPartsTransforms(revert);
        }
    }
    m_dragInitialParts.clear();
    m_dragLatestTransforms.clear();
    m_activeHandle = GizmoHandle::None;
    m_state = (m_gizmoManager && m_gizmoManager->mode() == GizmoMode::LayFlat)
                  ? State::PickFaceForLayFlat
                  : State::Idle;
    if (m_gizmoManager) {
        m_gizmoManager->clearDragFeedback();
        m_gizmoManager->setHoveredHandle(GizmoHandle::None);
    }
    if (m_cursorHint) {
        m_cursorHint(false, false, m_state == State::PickFaceForLayFlat);
    }
}

bool BuildPlateInteractorStyle::computeDisplayRay(int x, int y, Scene::Vec3& outOrigin, Scene::Vec3& outDir) const {
    if (!m_sceneRenderer) {
        return false;
    }
    double nearWorld[4] = {0, 0, 0, 1};
    double farWorld[4] = {0, 0, 0, 1};

    m_sceneRenderer->SetDisplayPoint(static_cast<double>(x), static_cast<double>(y), 0.0);
    m_sceneRenderer->DisplayToWorld();
    m_sceneRenderer->GetWorldPoint(nearWorld);

    m_sceneRenderer->SetDisplayPoint(static_cast<double>(x), static_cast<double>(y), 1.0);
    m_sceneRenderer->DisplayToWorld();
    m_sceneRenderer->GetWorldPoint(farWorld);

    if (std::abs(nearWorld[3]) < 1e-12 || std::abs(farWorld[3]) < 1e-12) {
        return false;
    }

    for (int i = 0; i < 3; ++i) {
        nearWorld[i] /= nearWorld[3];
        farWorld[i] /= farWorld[3];
    }

    outOrigin = {nearWorld[0], nearWorld[1], nearWorld[2]};
    outDir = Scene::TransformMath::normalize({
        farWorld[0] - nearWorld[0],
        farWorld[1] - nearWorld[1],
        farWorld[2] - nearWorld[2]
    });
    return Scene::TransformMath::norm(outDir) > 0.5;
}

bool BuildPlateInteractorStyle::intersectPlane(const Scene::Vec3& rayOrigin,
                                               const Scene::Vec3& rayDir,
                                               const Scene::Vec3& planePoint,
                                               const Scene::Vec3& planeNormal,
                                               Scene::Vec3& outHit) const {
    const double denom = Scene::TransformMath::dot(rayDir, planeNormal);
    if (std::abs(denom) < 1e-6) {
        return false;
    }
    const Scene::Vec3 diff = {
        planePoint[0] - rayOrigin[0],
        planePoint[1] - rayOrigin[1],
        planePoint[2] - rayOrigin[2]
    };
    const double t = Scene::TransformMath::dot(diff, planeNormal) / denom;
    if (t < 0.0) {
        return false;
    }
    outHit = {
        rayOrigin[0] + t * rayDir[0],
        rayOrigin[1] + t * rayDir[1],
        rayOrigin[2] + t * rayDir[2]
    };
    return true;
}

double BuildPlateInteractorStyle::closestAxisParam(const Scene::Vec3& rayOrigin,
                                                   const Scene::Vec3& rayDir,
                                                   const Scene::Vec3& axisOrigin,
                                                   const Scene::Vec3& axisDir) const {
    // Closed-form closest point on line L(s) = axisOrigin + s*axisDir to ray R(t) = rayOrigin + t*rayDir
    const Scene::Vec3 w0 = {
        axisOrigin[0] - rayOrigin[0],
        axisOrigin[1] - rayOrigin[1],
        axisOrigin[2] - rayOrigin[2]
    };
    const double b = Scene::TransformMath::dot(axisDir, rayDir);
    const double d = Scene::TransformMath::dot(axisDir, w0);
    const double e = Scene::TransformMath::dot(rayDir, w0);
    const double denom = 1.0 - b * b;
    if (std::abs(denom) < 1e-5) {
        return 0.0;
    }
    return (b * e - d) / denom;
}

void BuildPlateInteractorStyle::beginTranslateDrag(GizmoHandle handle, int mouseX, int mouseY) {
    if (!m_scene || !m_gizmoManager) {
        return;
    }
    m_dragInitialParts.clear();
    m_dragLatestTransforms.clear();

    for (Scene::PartId id : m_scene->selectedPartIds()) {
        if (const Scene::ScenePart* p = m_scene->part(id)) {
            m_dragInitialParts.push_back({id, p->transform, p->rawBounds.center()});
        }
    }
    if (m_dragInitialParts.empty()) {
        return;
    }

    m_activeHandle = handle;
    m_dragPivot = m_gizmoManager->center();
    m_dragAxis = TransformGizmoManager::axisForHandle(handle);

    Scene::Vec3 rayOrigin{}, rayDir{};
    if (!computeDisplayRay(mouseX, mouseY, rayOrigin, rayDir)) {
        return;
    }

    if (handle == GizmoHandle::TranslateXY) {
        if (!intersectPlane(rayOrigin, rayDir, m_dragPivot, {0.0, 0.0, 1.0}, m_dragStartPlaneHit)) {
            m_dragStartPlaneHit = m_dragPivot;
        }
    } else {
        m_dragStartAxisParam = closestAxisParam(rayOrigin, rayDir, m_dragPivot, m_dragAxis);
    }

    m_state = State::DragTranslate;
    if (m_cursorHint) {
        m_cursorHint(true, true, false);
    }
}

void BuildPlateInteractorStyle::updateTranslateDrag(int mouseX, int mouseY) {
    if (!m_scene || !m_gizmoManager || m_dragInitialParts.empty()) {
        return;
    }
    Scene::Vec3 rayOrigin{}, rayDir{};
    if (!computeDisplayRay(mouseX, mouseY, rayOrigin, rayDir)) {
        return;
    }

    Scene::Vec3 delta{0.0, 0.0, 0.0};
    if (m_activeHandle == GizmoHandle::TranslateXY) {
        Scene::Vec3 hit{};
        if (!intersectPlane(rayOrigin, rayDir, m_dragPivot, {0.0, 0.0, 1.0}, hit)) {
            return;
        }
        delta[0] = hit[0] - m_dragStartPlaneHit[0];
        delta[1] = hit[1] - m_dragStartPlaneHit[1];
    } else {
        const double s = closestAxisParam(rayOrigin, rayDir, m_dragPivot, m_dragAxis);
        const double ds = s - m_dragStartAxisParam;
        delta = {ds * m_dragAxis[0], ds * m_dragAxis[1], ds * m_dragAxis[2]};
    }

    // Optional Shift precision / 1mm grid snapping on translation
    if (this->GetInteractor() && this->GetInteractor()->GetShiftKey()) {
        for (int k = 0; k < 3; ++k) {
            delta[k] = std::round(delta[k]);
        }
    }

    m_dragLatestTransforms.clear();
    m_dragLatestTransforms.reserve(m_dragInitialParts.size());
    double clampedDeltaZ = delta[2];
    for (const auto& item : m_dragInitialParts) {
        Scene::PartTransform next = item.initialTransform;
        next.translation[0] += delta[0];
        next.translation[1] += delta[1];
        next.translation[2] += delta[2];
        if (m_activeHandle == GizmoHandle::TranslateZ) {
            const Scene::PartTransform clamped = m_scene->computeClampedAbovePlateTransform(item.id, next, true);
            clampedDeltaZ = clamped.translation[2] - item.initialTransform.translation[2];
            next = clamped;
        }
        m_dragLatestTransforms.emplace_back(item.id, next);
    }

    if (m_activeHandle == GizmoHandle::TranslateZ) {
        delta[2] = clampedDeltaZ;
    }

    m_scene->setPartsTransforms(m_dragLatestTransforms);
    m_gizmoManager->setCenter({
        m_dragPivot[0] + delta[0],
        m_dragPivot[1] + delta[1],
        m_dragPivot[2] + delta[2]
    });
    m_gizmoManager->updateTranslationFeedback(m_activeHandle, delta);
    requestRender();
}

void BuildPlateInteractorStyle::beginRotateDrag(GizmoHandle handle, int mouseX, int mouseY) {
    if (!m_scene || !m_gizmoManager || !m_sceneRenderer) {
        return;
    }
    m_dragInitialParts.clear();
    m_dragLatestTransforms.clear();

    for (Scene::PartId id : m_scene->selectedPartIds()) {
        if (const Scene::ScenePart* p = m_scene->part(id)) {
            m_dragInitialParts.push_back({id, p->transform, p->rawBounds.center()});
        }
    }
    if (m_dragInitialParts.empty()) {
        return;
    }

    m_activeHandle = handle;
    m_dragPivot = m_gizmoManager->center();
    m_dragAxis = TransformGizmoManager::axisForHandle(handle);
    m_dragStartMouse[0] = mouseX;
    m_dragStartMouse[1] = mouseY;
    m_prevRawAngle = 0.0;
    m_accumulatedAngleRad = 0.0;

    Scene::Vec3 rayOrigin{}, rayDir{};
    if (!computeDisplayRay(mouseX, mouseY, rayOrigin, rayDir)) {
        return;
    }

    // Grazing-angle check: if view ray is nearly parallel to ring plane (|rayDir . axis| < 0.16),
    // switch smoothly to 2D screen-tangent drag so the ring never spins wildly!
    const double cosAngle = std::abs(Scene::TransformMath::dot(rayDir, m_dragAxis));
    Scene::Vec3 hit{};
    if (cosAngle >= 0.16 && intersectPlane(rayOrigin, rayDir, m_dragPivot, m_dragAxis, hit)) {
        Scene::Vec3 rVec = {hit[0] - m_dragPivot[0], hit[1] - m_dragPivot[1], hit[2] - m_dragPivot[2]};
        if (Scene::TransformMath::norm(rVec) > 1e-4) {
            m_rotateGrazingMode = false;
            m_rotBasisU = Scene::TransformMath::normalize(rVec);
            m_rotBasisV = Scene::TransformMath::normalize(Scene::TransformMath::cross(m_dragAxis, m_rotBasisU));
        } else {
            m_rotateGrazingMode = true;
        }
    } else {
        m_rotateGrazingMode = true;
    }

    if (m_rotateGrazingMode) {
        // Choose an orthonormal basis on the ring plane facing the camera
        Scene::Vec3 fallbackRef = (std::abs(m_dragAxis[0]) < 0.9) ? Scene::Vec3{1.0, 0.0, 0.0} : Scene::Vec3{0.0, 1.0, 0.0};
        m_rotBasisU = Scene::TransformMath::normalize(Scene::TransformMath::cross(m_dragAxis, fallbackRef));
        m_rotBasisV = Scene::TransformMath::normalize(Scene::TransformMath::cross(m_dragAxis, m_rotBasisU));

        // Project 3D tangent at ring front onto 2D screen space
        const double R = m_gizmoManager->currentWorldScale();
        const Scene::Vec3 p0 = {m_dragPivot[0] + R * m_rotBasisU[0],
                                m_dragPivot[1] + R * m_rotBasisU[1],
                                m_dragPivot[2] + R * m_rotBasisU[2]};
        const Scene::Vec3 p1 = {p0[0] + R * 0.25 * m_rotBasisV[0],
                                p0[1] + R * 0.25 * m_rotBasisV[1],
                                p0[2] + R * 0.25 * m_rotBasisV[2]};
        double d0[3], d1[3];
        m_sceneRenderer->SetWorldPoint(p0[0], p0[1], p0[2], 1.0);
        m_sceneRenderer->WorldToDisplay();
        m_sceneRenderer->GetDisplayPoint(d0);

        m_sceneRenderer->SetWorldPoint(p1[0], p1[1], p1[2], 1.0);
        m_sceneRenderer->WorldToDisplay();
        m_sceneRenderer->GetDisplayPoint(d1);

        double tx = d1[0] - d0[0];
        double ty = d1[1] - d0[1];
        const double tLen = std::hypot(tx, ty);
        if (tLen > 1e-3) {
            m_rotScreenTangent[0] = tx / tLen;
            m_rotScreenTangent[1] = ty / tLen;
        } else {
            m_rotScreenTangent[0] = 1.0;
            m_rotScreenTangent[1] = 0.0;
        }
    }

    m_state = State::DragRotate;
    if (m_cursorHint) {
        m_cursorHint(true, true, false);
    }
}

void BuildPlateInteractorStyle::updateRotateDrag(int mouseX, int mouseY) {
    if (!m_scene || !m_gizmoManager || m_dragInitialParts.empty()) {
        return;
    }

    bool shouldSnap = (this->GetInteractor() && this->GetInteractor()->GetShiftKey());

    if (m_rotateGrazingMode) {
        const double dx = static_cast<double>(mouseX - m_dragStartMouse[0]);
        const double dy = static_cast<double>(mouseY - m_dragStartMouse[1]);
        const double projPx = dx * m_rotScreenTangent[0] + dy * m_rotScreenTangent[1];
        m_accumulatedAngleRad = Scene::TransformMath::degToRad(projPx * 0.45);
    } else {
        Scene::Vec3 rayOrigin{}, rayDir{};
        if (!computeDisplayRay(mouseX, mouseY, rayOrigin, rayDir)) {
            return;
        }
        Scene::Vec3 hit{};
        if (!intersectPlane(rayOrigin, rayDir, m_dragPivot, m_dragAxis, hit)) {
            return;
        }
        const Scene::Vec3 rVec = {hit[0] - m_dragPivot[0], hit[1] - m_dragPivot[1], hit[2] - m_dragPivot[2]};
        const double radialDist = Scene::TransformMath::norm(rVec);
        if (radialDist < 1e-4) {
            return;
        }

        // Dual-zone smart snapping: inside the wheel (< 0.90 * gizmoRadius) snaps to 15-deg ticks;
        // outside the wheel gives smooth 0.1-deg fine control!
        if (radialDist < 0.90 * m_gizmoManager->currentWorldScale()) {
            shouldSnap = true;
        }

        const double cu = Scene::TransformMath::dot(rVec, m_rotBasisU);
        const double cv = Scene::TransformMath::dot(rVec, m_rotBasisV);
        const double rawAngle = std::atan2(cv, cu);

        double stepDelta = rawAngle - m_prevRawAngle;
        while (stepDelta >  Scene::TransformMath::kPi) stepDelta -= 2.0 * Scene::TransformMath::kPi;
        while (stepDelta < -Scene::TransformMath::kPi) stepDelta += 2.0 * Scene::TransformMath::kPi;

        m_accumulatedAngleRad += stepDelta;
        m_prevRawAngle = rawAngle;
    }

    double appliedAngleRad = m_accumulatedAngleRad;
    if (shouldSnap) {
        const double snapStepRad = Scene::TransformMath::degToRad(15.0);
        appliedAngleRad = std::round(appliedAngleRad / snapStepRad) * snapStepRad;
    } else {
        const double fineStepRad = Scene::TransformMath::degToRad(0.1);
        appliedAngleRad = std::round(appliedAngleRad / fineStepRad) * fineStepRad;
    }

    const Scene::Quat deltaQuat = Scene::TransformMath::fromAxisAngle(m_dragAxis, appliedAngleRad);

    m_dragLatestTransforms.clear();
    m_dragLatestTransforms.reserve(m_dragInitialParts.size());
    for (const auto& item : m_dragInitialParts) {
        Scene::PartTransform next = item.initialTransform;
        next.rotationQuat = Scene::TransformMath::multiplyQuat(deltaQuat, item.initialTransform.rotationQuat);

        // Rotate each part's center cleanly around the shared gizmo pivot m_dragPivot
        const Scene::Vec3 p0 = {
            item.initialTransform.translation[0] + item.rawCenter[0],
            item.initialTransform.translation[1] + item.rawCenter[1],
            item.initialTransform.translation[2] + item.rawCenter[2]
        };
        const Scene::Vec3 offset = {p0[0] - m_dragPivot[0], p0[1] - m_dragPivot[1], p0[2] - m_dragPivot[2]};
        const Scene::Vec3 rotatedOffset = Scene::TransformMath::rotateVector(deltaQuat, offset);
        next.translation = {
            m_dragPivot[0] + rotatedOffset[0] - item.rawCenter[0],
            m_dragPivot[1] + rotatedOffset[1] - item.rawCenter[1],
            m_dragPivot[2] + rotatedOffset[2] - item.rawCenter[2]
        };
        m_dragLatestTransforms.emplace_back(item.id, next);
    }

    m_scene->setPartsTransforms(m_dragLatestTransforms);
    m_gizmoManager->updateRotationFeedback(m_activeHandle, m_rotBasisU, appliedAngleRad, shouldSnap);
    requestRender();
}

bool BuildPlateInteractorStyle::pickCoplanarFaceNormal(int mouseX,
                                                       int mouseY,
                                                       Scene::PartId& outPartId,
                                                       Scene::Vec3& outWorldNormal) const {
    if (!m_sceneRenderer || !m_scenePicker || !m_actorToPart || !m_scene) {
        return false;
    }
    if (!m_scenePicker->Pick(mouseX, mouseY, 0.0, m_sceneRenderer)) {
        return false;
    }
    vtkActor* actor = m_scenePicker->GetActor();
    const vtkIdType cellId = m_scenePicker->GetCellId();
    if (!actor || cellId < 0) {
        return false;
    }
    const Scene::PartId pid = m_actorToPart(actor);
    const Scene::ScenePart* part = m_scene->part(pid);
    if (!part || !part->mesh || cellId >= part->mesh->GetNumberOfCells()) {
        return false;
    }

    // Compute raw triangle normal & area-weighted average over nearby coplanar facets (angle < 2 deg)
    auto triangleNormalAndArea = [&](vtkIdType cid, Scene::Vec3& nOut, double& areaOut) -> bool {
        vtkCell* cell = part->mesh->GetCell(cid);
        if (!cell || cell->GetNumberOfPoints() < 3) return false;
        double p0[3], p1[3], p2[3];
        part->mesh->GetPoint(cell->GetPointId(0), p0);
        part->mesh->GetPoint(cell->GetPointId(1), p1);
        part->mesh->GetPoint(cell->GetPointId(2), p2);
        const Scene::Vec3 e1 = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
        const Scene::Vec3 e2 = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
        const Scene::Vec3 cr = Scene::TransformMath::cross(e1, e2);
        const double len = Scene::TransformMath::norm(cr);
        if (len < 1e-12) return false;
        nOut = {cr[0] / len, cr[1] / len, cr[2] / len};
        areaOut = 0.5 * len;
        return true;
    };

    Scene::Vec3 seedNormal{};
    double seedArea = 0.0;
    if (!triangleNormalAndArea(cellId, seedNormal, seedArea)) {
        return false;
    }

    // Local coplanar patch BFS (capped to 250 facets for instant response on large meshes)
    part->mesh->BuildLinks();
    const double cosThresh = std::cos(Scene::TransformMath::degToRad(2.0));
    Scene::Vec3 accumNormal = {seedNormal[0] * seedArea, seedNormal[1] * seedArea, seedNormal[2] * seedArea};

    std::queue<vtkIdType> q;
    std::unordered_set<vtkIdType> visited;
    q.push(cellId);
    visited.insert(cellId);

    while (!q.empty() && visited.size() < 250) {
        const vtkIdType cur = q.front();
        q.pop();
        vtkCell* c = part->mesh->GetCell(cur);
        if (!c) continue;
        for (vtkIdType pi = 0; pi < c->GetNumberOfPoints(); ++pi) {
            const vtkIdType ptId = c->GetPointId(pi);
            vtkIdType ncells = 0;
            vtkIdType* cells = nullptr;
            part->mesh->GetPointCells(ptId, ncells, cells);
            for (vtkIdType ci = 0; ci < ncells; ++ci) {
                const vtkIdType nb = cells[ci];
                if (visited.find(nb) != visited.end()) continue;
                Scene::Vec3 nbNorm{};
                double nbArea = 0.0;
                if (triangleNormalAndArea(nb, nbNorm, nbArea) &&
                    Scene::TransformMath::dot(seedNormal, nbNorm) >= cosThresh) {
                    visited.insert(nb);
                    q.push(nb);
                    accumNormal[0] += nbNorm[0] * nbArea;
                    accumNormal[1] += nbNorm[1] * nbArea;
                    accumNormal[2] += nbNorm[2] * nbArea;
                }
            }
        }
    }

    const Scene::Vec3 localAvgNormal = Scene::TransformMath::normalize(accumNormal);
    outWorldNormal = Scene::TransformMath::normalize(
        Scene::TransformMath::rotateVector(part->transform.rotationQuat, localAvgNormal));
    outPartId = pid;
    return Scene::TransformMath::norm(outWorldNormal) > 0.5;
}

void BuildPlateInteractorStyle::OnMouseMove() {
    vtkRenderWindowInteractor* rwi = this->GetInteractor();
    if (!rwi) {
        return;
    }
    const int* pos = rwi->GetEventPosition();

    // Update live build-plate XY coordinate readout on Z=0 plane
    if (m_worldCoordCallback) {
        Scene::Vec3 ro{}, rd{}, hit{};
        if (computeDisplayRay(pos[0], pos[1], ro, rd) && intersectPlane(ro, rd, {0, 0, 0}, {0, 0, 1}, hit)) {
            m_worldCoordCallback(hit[0], hit[1], 0.0);
        }
    }

    if (m_state == State::DragTranslate) {
        updateTranslateDrag(pos[0], pos[1]);
        return;
    }
    if (m_state == State::DragRotate) {
        updateRotateDrag(pos[0], pos[1]);
        return;
    }
    if (m_state == State::CameraManipulate) {
        vtkInteractorStyleTrackballCamera::OnMouseMove();
        if (m_gizmoManager && m_gizmoManager->isVisible()) {
            m_gizmoManager->updateScreenScale();
        }
        return;
    }

    if (m_gizmoManager && m_gizmoManager->mode() == GizmoMode::LayFlat) {
        m_state = State::PickFaceForLayFlat;
        if (m_cursorHint) m_cursorHint(false, false, true);
        return;
    }

    // Hover test against Layer 1 gizmo handles
    GizmoHandle hovered = GizmoHandle::None;
    if (m_gizmoManager && m_gizmoManager->isVisible() && m_gizmoRenderer) {
        if (m_gizmoPicker->Pick(pos[0], pos[1], 0.0, m_gizmoRenderer)) {
            hovered = m_gizmoManager->handleForPickedActor(m_gizmoPicker->GetActor());
        }
    }

    if (m_gizmoManager && hovered != m_gizmoManager->hoveredHandle()) {
        m_gizmoManager->setHoveredHandle(hovered);
        requestRender();
    }
    m_state = (hovered != GizmoHandle::None) ? State::HoverGizmo : State::Idle;
    if (m_cursorHint) {
        m_cursorHint(hovered != GizmoHandle::None, false, false);
    }
}

void BuildPlateInteractorStyle::OnLeftButtonDown() {
    vtkRenderWindowInteractor* rwi = this->GetInteractor();
    if (!rwi) {
        return;
    }
    const int* pos = rwi->GetEventPosition();

    // 1. Lay-Flat face pick mode
    if (m_gizmoManager && m_gizmoManager->mode() == GizmoMode::LayFlat) {
        Scene::PartId pid = -1;
        Scene::Vec3 worldNormal{};
        if (pickCoplanarFaceNormal(pos[0], pos[1], pid, worldNormal)) {
            if (m_scene) m_scene->selectSingle(pid);
            if (m_layFlatCallback) m_layFlatCallback(pid, worldNormal);
        }
        return;
    }

    // 2. Priority hit-test on Layer 1 3D Gizmo handles
    if (m_gizmoManager && m_gizmoManager->isVisible() && m_gizmoRenderer) {
        if (m_gizmoPicker->Pick(pos[0], pos[1], 0.0, m_gizmoRenderer)) {
            const GizmoHandle h = m_gizmoManager->handleForPickedActor(m_gizmoPicker->GetActor());
            if (h == GizmoHandle::TranslateX || h == GizmoHandle::TranslateY ||
                h == GizmoHandle::TranslateZ || h == GizmoHandle::TranslateXY) {
                beginTranslateDrag(h, pos[0], pos[1]);
                return;
            }
            if (h == GizmoHandle::RotateX || h == GizmoHandle::RotateY || h == GizmoHandle::RotateZ) {
                beginRotateDrag(h, pos[0], pos[1]);
                return;
            }
        }
    }

    // 3. Hit-test on Layer 0 3D scene parts (instant 0ms selection)
    if (m_sceneRenderer && m_scenePicker && m_scene && m_actorToPart) {
        if (m_scenePicker->Pick(pos[0], pos[1], 0.0, m_sceneRenderer)) {
            vtkActor* pickedActor = m_scenePicker->GetActor();
            const Scene::PartId pid = m_actorToPart(pickedActor);
            if (pid > 0) {
                if (rwi->GetRepeatCount() > 0) {
                    // Double-click focuses camera on part
                    m_scene->selectSingle(pid);
                    if (m_focusPartCallback) m_focusPartCallback(pid);
                    return;
                }
                if (rwi->GetControlKey()) {
                    m_scene->toggleSelection(pid);
                } else if (!m_scene->isSelected(pid) || m_scene->selectedPartIds().size() > 1) {
                    m_scene->selectSingle(pid);
                }
                requestRender();
                return;
            }
        }
    }

    // 4. Clicked empty background: clear selection (unless Ctrl held) and enter Camera Orbit
    if (m_scene && !rwi->GetControlKey()) {
        m_scene->clearSelection();
    }
    m_state = State::CameraManipulate;
    vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
}

void BuildPlateInteractorStyle::OnLeftButtonUp() {
    if (m_state == State::DragTranslate || m_state == State::DragRotate) {
        const bool wasRotate = (m_state == State::DragRotate);
        m_state = State::Idle;
        m_activeHandle = GizmoHandle::None;
        if (m_gizmoManager) {
            m_gizmoManager->clearDragFeedback();
            Scene::Aabb3 selBounds{};
            if (m_scene && m_scene->selectionWorldBounds(selBounds)) {
                m_gizmoManager->setCenter(selBounds.center());
            }
        }
        if (m_cursorHint) {
            m_cursorHint(false, false, false);
        }

        // Push a single atomic QUndoCommand if transform actually changed
        if (!m_dragInitialParts.empty() && m_dragLatestTransforms.size() == m_dragInitialParts.size()) {
            if (wasRotate && m_scene) {
                for (auto& pair : m_dragLatestTransforms) {
                    pair.second = m_scene->computeClampedAbovePlateTransform(pair.first, pair.second, true);
                }
                m_scene->setPartsTransforms(m_dragLatestTransforms);
                if (m_gizmoManager) {
                    Scene::Aabb3 selBounds{};
                    if (m_scene->selectionWorldBounds(selBounds)) {
                        m_gizmoManager->setCenter(selBounds.center());
                    }
                }
            }
            bool changed = false;
            std::vector<std::pair<Scene::PartId, Scene::PartTransform>> before;
            before.reserve(m_dragInitialParts.size());
            for (std::size_t i = 0; i < m_dragInitialParts.size(); ++i) {
                before.emplace_back(m_dragInitialParts[i].id, m_dragInitialParts[i].initialTransform);
                if (!m_dragInitialParts[i].initialTransform.approximatelyEquals(m_dragLatestTransforms[i].second)) {
                    changed = true;
                }
            }
            if (changed && m_commitTransforms) {
                m_commitTransforms(before, m_dragLatestTransforms, wasRotate ? "Rotate Part" : "Move Part");
            }
        }
        m_dragInitialParts.clear();
        m_dragLatestTransforms.clear();
        requestRender();
        return;
    }

    if (m_state == State::CameraManipulate) {
        m_state = State::Idle;
        vtkInteractorStyleTrackballCamera::OnLeftButtonUp();
        if (m_gizmoManager && m_gizmoManager->isVisible()) {
            m_gizmoManager->updateScreenScale();
            requestRender();
        }
    }
}

void BuildPlateInteractorStyle::OnRightButtonDown() {
    if (m_state == State::DragTranslate || m_state == State::DragRotate) {
        cancelActiveInteraction();
        requestRender();
        return;
    }
    m_state = State::CameraManipulate;
    // Map right-drag to camera orbit (standard CAD convenience)
    vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
}

void BuildPlateInteractorStyle::OnRightButtonUp() {
    if (m_state == State::CameraManipulate) {
        m_state = State::Idle;
        vtkInteractorStyleTrackballCamera::OnLeftButtonUp();
        if (m_gizmoManager && m_gizmoManager->isVisible()) {
            m_gizmoManager->updateScreenScale();
            requestRender();
        }
    }
}

void BuildPlateInteractorStyle::OnMiddleButtonDown() {
    if (m_state == State::DragTranslate || m_state == State::DragRotate) {
        return;
    }
    m_state = State::CameraManipulate;
    vtkInteractorStyleTrackballCamera::OnMiddleButtonDown();
}

void BuildPlateInteractorStyle::OnMiddleButtonUp() {
    if (m_state == State::CameraManipulate) {
        m_state = State::Idle;
        vtkInteractorStyleTrackballCamera::OnMiddleButtonUp();
        if (m_gizmoManager && m_gizmoManager->isVisible()) {
            m_gizmoManager->updateScreenScale();
            requestRender();
        }
    }
}

void BuildPlateInteractorStyle::OnMouseWheelForward() {
    vtkInteractorStyleTrackballCamera::OnMouseWheelForward();
    if (m_gizmoManager && m_gizmoManager->isVisible()) {
        m_gizmoManager->updateScreenScale();
        requestRender();
    }
}

void BuildPlateInteractorStyle::OnMouseWheelBackward() {
    vtkInteractorStyleTrackballCamera::OnMouseWheelBackward();
    if (m_gizmoManager && m_gizmoManager->isVisible()) {
        m_gizmoManager->updateScreenScale();
        requestRender();
    }
}

void BuildPlateInteractorStyle::OnKeyPress() {
    // Suppress VTK's built-in 'w'/'s'/'r'/'3'/'e'/'q' wireframe/stereo/quit shortcuts
    // so Qt QAction shortcuts (Q/T/R/F/Del/Ctrl+Z/Ctrl+D/Space) work cleanly without conflicts!
    vtkRenderWindowInteractor* rwi = this->GetInteractor();
    if (!rwi) return;
    const std::string key = rwi->GetKeySym() ? rwi->GetKeySym() : "";
    if (key == "Escape") {
        if (m_state == State::DragTranslate || m_state == State::DragRotate) {
            cancelActiveInteraction();
            requestRender();
        } else if (m_gizmoManager && m_gizmoManager->mode() == GizmoMode::LayFlat) {
            m_gizmoManager->setMode(GizmoMode::Select);
            m_state = State::Idle;
            if (m_cursorHint) m_cursorHint(false, false, false);
            requestRender();
        } else if (m_scene) {
            m_scene->clearSelection();
        }
    }
}

void BuildPlateInteractorStyle::requestRender() {
    if (this->GetInteractor() && this->GetInteractor()->GetRenderWindow()) {
        this->GetInteractor()->GetRenderWindow()->Render();
    }
}

} // namespace Infrastructure
} // namespace MarcSLM

