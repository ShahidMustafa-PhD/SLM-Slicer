#ifndef MARCSLM_INFRASTRUCTURE_VTK_BUILDPLATEINTERACTORSTYLE_HPP
#define MARCSLM_INFRASTRUCTURE_VTK_BUILDPLATEINTERACTORSTYLE_HPP

#include "TransformGizmoManager.hpp"
#include "../scene/BuildPlateScene.hpp"

#include <vtkCellPicker.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace MarcSLM {
namespace Infrastructure {

/**
 * @brief Explicit CAD state-machine VTK interactor style for MarcSLM.
 *
 * Guarantees:
 * - Instant 0ms click selection (no legacy 250ms timer lag).
 * - Strict input priority: active Layer 1 gizmo handles capture left-drag; empty space orbits camera.
 * - Ray-plane + grazing-angle tangent fallback math for smooth rotation wheel drags at every camera angle.
 * - Holds zero raw owning pointers to parts or actors; cancels drag safely if scene mutates mid-drag.
 */
class BuildPlateInteractorStyle : public vtkInteractorStyleTrackballCamera {
public:
    enum class State {
        Idle = 0,
        HoverGizmo,
        DragTranslate,
        DragRotate,
        PickFaceForLayFlat,
        CameraManipulate
    };

    static BuildPlateInteractorStyle* New();
    vtkTypeMacro(BuildPlateInteractorStyle, vtkInteractorStyleTrackballCamera);

    BuildPlateInteractorStyle();
    ~BuildPlateInteractorStyle() override = default;

    void configure(Scene::BuildPlateScene* scene,
                   vtkRenderer* sceneRenderer,
                   vtkRenderer* gizmoRenderer,
                   TransformGizmoManager* gizmoManager);

    // Callbacks into BuildPlateViewport / Qt layer
    using ActorToPartCallback = std::function<Scene::PartId(vtkActor*)>;
    using CommitTransformsCallback = std::function<void(
        const std::vector<std::pair<Scene::PartId, Scene::PartTransform>>& before,
        const std::vector<std::pair<Scene::PartId, Scene::PartTransform>>& after,
        const QString& commandText)>;
    using LayFlatCallback = std::function<void(Scene::PartId partId, const Scene::Vec3& worldNormal)>;
    using CursorHintCallback = std::function<void(bool overGizmo, bool dragging, bool layFlatMode)>;
    using WorldCoordCallback = std::function<void(double x, double y, double z)>;
    using FocusPartCallback = std::function<void(Scene::PartId partId)>;

    void setActorToPartCallback(ActorToPartCallback cb) { m_actorToPart = std::move(cb); }
    void setCommitTransformsCallback(CommitTransformsCallback cb) { m_commitTransforms = std::move(cb); }
    void setLayFlatCallback(LayFlatCallback cb) { m_layFlatCallback = std::move(cb); }
    void setCursorHintCallback(CursorHintCallback cb) { m_cursorHint = std::move(cb); }
    void setWorldCoordCallback(WorldCoordCallback cb) { m_worldCoordCallback = std::move(cb); }
    void setFocusPartCallback(FocusPartCallback cb) { m_focusPartCallback = std::move(cb); }

    void cancelActiveInteraction();
    State currentState() const noexcept { return m_state; }

    // VTK event overrides
    void OnMouseMove() override;
    void OnLeftButtonDown() override;
    void OnLeftButtonUp() override;
    void OnRightButtonDown() override;
    void OnRightButtonUp() override;
    void OnMiddleButtonDown() override;
    void OnMiddleButtonUp() override;
    void OnMouseWheelForward() override;
    void OnMouseWheelBackward() override;
    void OnKeyPress() override;

private:
    struct DragPartInitial {
        Scene::PartId id = 0;
        Scene::PartTransform initialTransform;
        Scene::Vec3 rawCenter{0.0, 0.0, 0.0};
    };

    bool computeDisplayRay(int x, int y, Scene::Vec3& outOrigin, Scene::Vec3& outDir) const;
    bool intersectPlane(const Scene::Vec3& rayOrigin,
                        const Scene::Vec3& rayDir,
                        const Scene::Vec3& planePoint,
                        const Scene::Vec3& planeNormal,
                        Scene::Vec3& outHit) const;
    double closestAxisParam(const Scene::Vec3& rayOrigin,
                            const Scene::Vec3& rayDir,
                            const Scene::Vec3& axisOrigin,
                            const Scene::Vec3& axisDir) const;

    void beginTranslateDrag(GizmoHandle handle, int mouseX, int mouseY);
    void updateTranslateDrag(int mouseX, int mouseY);

    void beginRotateDrag(GizmoHandle handle, int mouseX, int mouseY);
    void updateRotateDrag(int mouseX, int mouseY);

    bool pickCoplanarFaceNormal(int mouseX, int mouseY, Scene::PartId& outPartId, Scene::Vec3& outWorldNormal) const;
    void requestRender();

    Scene::BuildPlateScene* m_scene = nullptr;
    vtkRenderer* m_sceneRenderer = nullptr;
    vtkRenderer* m_gizmoRenderer = nullptr;
    TransformGizmoManager* m_gizmoManager = nullptr;

    vtkSmartPointer<vtkCellPicker> m_gizmoPicker;
    vtkSmartPointer<vtkCellPicker> m_scenePicker;

    State m_state = State::Idle;
    GizmoHandle m_activeHandle = GizmoHandle::None;

    // Drag snapshot state
    Scene::Vec3 m_dragPivot{0.0, 0.0, 0.0};
    Scene::Vec3 m_dragAxis{0.0, 0.0, 1.0};
    double m_dragStartAxisParam = 0.0;
    Scene::Vec3 m_dragStartPlaneHit{0.0, 0.0, 0.0};

    // Rotation drag basis & unwrapping
    bool m_rotateGrazingMode = false;
    Scene::Vec3 m_rotBasisU{1.0, 0.0, 0.0};
    Scene::Vec3 m_rotBasisV{0.0, 1.0, 0.0};
    double m_rotScreenTangent[2] = {1.0, 0.0};
    int m_dragStartMouse[2] = {0, 0};
    double m_prevRawAngle = 0.0;
    double m_accumulatedAngleRad = 0.0;

    std::vector<DragPartInitial> m_dragInitialParts;
    std::vector<std::pair<Scene::PartId, Scene::PartTransform>> m_dragLatestTransforms;

    ActorToPartCallback m_actorToPart;
    CommitTransformsCallback m_commitTransforms;
    LayFlatCallback m_layFlatCallback;
    CursorHintCallback m_cursorHint;
    WorldCoordCallback m_worldCoordCallback;
    FocusPartCallback m_focusPartCallback;
};

} // namespace Infrastructure
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_VTK_BUILDPLATEINTERACTORSTYLE_HPP

