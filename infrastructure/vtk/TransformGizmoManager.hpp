#ifndef MARCSLM_INFRASTRUCTURE_VTK_TRANSFORMGIZMOMANAGER_HPP
#define MARCSLM_INFRASTRUCTURE_VTK_TRANSFORMGIZMOMANAGER_HPP

#include "../../core/scene/PartTransform.hpp"

#include <vtkActor.h>
#include <vtkMatrix4x4.h>
#include <vtkPolyData.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>
#include <vtkTextActor.h>

#include <string>
#include <unordered_map>
#include <vector>

namespace MarcSLM {
namespace Infrastructure {

enum class GizmoMode {
    Select = 0,
    Translate,
    Rotate,
    LayFlat
};

enum class GizmoHandle {
    None = 0,
    TranslateX,
    TranslateY,
    TranslateZ,
    TranslateXY,
    RotateX,
    RotateY,
    RotateZ
};

/**
 * @brief Procedural CAD-grade 3D Translate & Rotate Gizmos rendered on VTK Layer 1 (foreground overlay).
 *
 * Features:
 * - Always visible (never occluded inside dense STL meshes because Layer 1 clears depth buffer).
 * - Constant screen-space sizing across zoom levels.
 * - Hover highlight, 15-degree tick marks on rotation wheels, live angular sweep sector arc,
 *   and live numeric HUD readout during drags.
 */
class TransformGizmoManager {
public:
    explicit TransformGizmoManager(vtkRenderer* overlayRenderer);
    ~TransformGizmoManager();

    TransformGizmoManager(const TransformGizmoManager&) = delete;
    TransformGizmoManager& operator=(const TransformGizmoManager&) = delete;

    void setMode(GizmoMode mode);
    GizmoMode mode() const noexcept { return m_mode; }

    void setVisible(bool visible);
    bool isVisible() const noexcept { return m_visible; }

    void setCenter(const Scene::Vec3& worldCenter);
    Scene::Vec3 center() const noexcept { return m_center; }

    // Recomputes world radius so gizmo stays ~140px on screen regardless of camera distance
    void updateScreenScale();
    double currentWorldScale() const noexcept { return m_worldScale; }

    // Hit-test pickable Layer 1 proxy actors
    GizmoHandle handleForPickedActor(vtkActor* actor) const;
    static Scene::Vec3 axisForHandle(GizmoHandle handle) noexcept;

    // Hover & active drag visual feedback
    void setHoveredHandle(GizmoHandle handle);
    GizmoHandle hoveredHandle() const noexcept { return m_hoveredHandle; }

    // Live angular sweep arc & HUD text during rotation/translation drags
    void updateRotationFeedback(GizmoHandle handle,
                                const Scene::Vec3& startDirUnit,
                                double deltaAngleRad,
                                bool snapped);
    void updateTranslationFeedback(GizmoHandle handle, const Scene::Vec3& deltaMm);
    void clearDragFeedback();

    void setHudBannerText(const std::string& text);

private:
    struct HandleVisual {
        GizmoHandle handle = GizmoHandle::None;
        Scene::Vec3 baseColor{1.0, 1.0, 1.0};
        double baseOpacity = 1.0;
        vtkSmartPointer<vtkActor> visualActor;
        vtkSmartPointer<vtkActor> pickProxyActor; // Thicker invisible hit tube for effortless picking
    };

    void buildTranslateActors();
    void buildRotateActors();
    void buildFeedbackActors();
    void syncActorVisibility();
    void syncTransformMatrices();
    void applyHighlightColors();

    vtkSmartPointer<vtkRenderer> m_overlayRenderer;
    GizmoMode m_mode = GizmoMode::Translate;
    bool m_visible = false;
    GizmoHandle m_hoveredHandle = GizmoHandle::None;

    Scene::Vec3 m_center{0.0, 0.0, 0.0};
    double m_worldScale = 25.0;
    vtkSmartPointer<vtkMatrix4x4> m_gizmoMatrix;

    std::vector<HandleVisual> m_translateHandles;
    std::vector<HandleVisual> m_rotateHandles;
    vtkSmartPointer<vtkActor> m_rotateTickRingX;
    vtkSmartPointer<vtkActor> m_rotateTickRingY;
    vtkSmartPointer<vtkActor> m_rotateTickRingZ;

    vtkSmartPointer<vtkPolyData> m_sweepSectorPoly;
    vtkSmartPointer<vtkActor> m_sweepSectorActor;
    vtkSmartPointer<vtkPolyData> m_sweepLinesPoly;
    vtkSmartPointer<vtkActor> m_sweepLinesActor;
    vtkSmartPointer<vtkTextActor> m_hudTextActor;
    std::string m_persistentBanner;
};

} // namespace Infrastructure
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_VTK_TRANSFORMGIZMOMANAGER_HPP

