#ifndef MARCSLM_INFRASTRUCTURE_VTK_BUILDPLATEVIEWPORT_HPP
#define MARCSLM_INFRASTRUCTURE_VTK_BUILDPLATEVIEWPORT_HPP

#include "BuildPlateInteractorStyle.hpp"
#include "../scene/BuildPlateScene.hpp"

#include <QVTKOpenGLNativeWidget.h>

#include <vtkActor.h>
#include <vtkMatrix4x4.h>
#include <vtkPolyDataMapper.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>

#include <functional>
#include <memory>
#include <unordered_map>

class QDragEnterEvent;
class QDropEvent;
class QKeyEvent;
class QUndoStack;
class vtkOutlineFilter;
class vtkOrientationMarkerWidget;

namespace MarcSLM {
namespace Infrastructure {

class BuildPlateViewport : public QVTKOpenGLNativeWidget {
    Q_OBJECT

public:
    enum class CameraPreset { Isometric, Top, Front, Back, Left, Right };

    explicit BuildPlateViewport(Scene::BuildPlateScene* scene,
                                QUndoStack* undoStack,
                                QWidget* parent = nullptr);
    ~BuildPlateViewport() override;

    BuildPlateViewport(const BuildPlateViewport&) = delete;
    BuildPlateViewport& operator=(const BuildPlateViewport&) = delete;

    void setMode(GizmoMode mode);
    GizmoMode mode() const noexcept;
    void setCameraPreset(CameraPreset preset);
    void fitAll();
    void focusPart(Scene::PartId id);
    void importFiles(const QStringList& paths);
    void setHudBannerText(const QString& text);

    Scene::PartId partIdForActor(vtkActor* actor) const;
    vtkRenderer* sceneRenderer() const noexcept { return m_sceneRenderer; }

    using CommitTransformsCallback = BuildPlateInteractorStyle::CommitTransformsCallback;
    using LayFlatCallback = BuildPlateInteractorStyle::LayFlatCallback;
    void setCommitTransformsCallback(CommitTransformsCallback callback);
    void setLayFlatCallback(LayFlatCallback callback);

signals:
    void logMessage(const QString& message);
    void worldCoordinateChanged(double x, double y, double z);
    void filesDropped(const QStringList& paths);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    struct PartRenderEntry {
        vtkSmartPointer<vtkPolyDataMapper> mapper;
        vtkSmartPointer<vtkActor> actor;
        vtkSmartPointer<vtkOutlineFilter> outlineFilter;
        vtkSmartPointer<vtkPolyDataMapper> outlineMapper;
        vtkSmartPointer<vtkActor> outlineActor;
        vtkSmartPointer<vtkMatrix4x4> matrix;
    };

    void createBuildPlateActors();
    void addOrUpdatePart(Scene::PartId id);
    void updateAllParts();
    void updateSelectionVisuals();
    void removePartActor(Scene::PartId id);
    void requestRender();
    void setCursorHint(bool overGizmo, bool dragging, bool layFlatMode);

    Scene::BuildPlateScene* m_scene = nullptr;
    QUndoStack* m_undoStack = nullptr;
    vtkSmartPointer<vtkRenderer> m_sceneRenderer;
    vtkSmartPointer<vtkRenderer> m_gizmoRenderer;
    std::unique_ptr<TransformGizmoManager> m_gizmoManager;
    vtkSmartPointer<BuildPlateInteractorStyle> m_interactorStyle;
    vtkSmartPointer<vtkOrientationMarkerWidget> m_axesWidget;
    vtkSmartPointer<vtkActor> m_plateActor;
    vtkSmartPointer<vtkActor> m_gridActor;
    std::unordered_map<Scene::PartId, PartRenderEntry> m_partActors;
};

} // namespace Infrastructure
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_VTK_BUILDPLATEVIEWPORT_HPP
