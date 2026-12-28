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

enum class SupportDisplayStyle {
    Translucent = 0,
    Solid,
    Wireframe
};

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
    void setAcceptedExtensions(const QStringList& extensions);
    void setHudBannerText(const QString& text);

    // 3D Support Structure visualization controls
    void setGlobalSupportsVisible(bool visible);
    bool globalSupportsVisible() const noexcept { return m_globalSupportsVisible; }

    void setSupportDisplayStyle(SupportDisplayStyle style);
    SupportDisplayStyle supportDisplayStyle() const noexcept { return m_supportStyle; }

    void setSupportOpacity(double opacity);
    double supportOpacity() const noexcept { return m_supportOpacity; }

    void applyVisualTheme(bool darkTheme);
    bool isDarkTheme() const noexcept { return m_darkTheme; }

    int supportActorCount() const noexcept { return static_cast<int>(m_supportActors.size()); }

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
    void gizmoModeChanged(MarcSLM::Infrastructure::GizmoMode mode);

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

    struct SupportRenderEntry {
        vtkSmartPointer<vtkPolyDataMapper> mapper;
        vtkSmartPointer<vtkActor> actor;
        vtkSmartPointer<vtkMatrix4x4> localToWorldMatrix;
    };

    void createBuildPlateActors();
    void addOrUpdatePart(Scene::PartId id);
    void addOrUpdateSupportActor(Scene::PartId id);
    void updateAllParts();
    void updateAllSupports();
    void updateSelectionVisuals();
    void removePartActor(Scene::PartId id);
    void removeSupportActor(Scene::PartId id);
    void requestRender();
    void setCursorHint(bool overGizmo, bool dragging, bool layFlatMode);
    bool isAcceptedDropFile(const QString& localPath) const;

    Scene::BuildPlateScene* m_scene = nullptr;
    QUndoStack* m_undoStack = nullptr;
    vtkSmartPointer<vtkRenderer> m_sceneRenderer;
    vtkSmartPointer<vtkRenderer> m_gizmoRenderer;
    std::unique_ptr<TransformGizmoManager> m_gizmoManager;
    vtkSmartPointer<BuildPlateInteractorStyle> m_interactorStyle;
    vtkSmartPointer<vtkOrientationMarkerWidget> m_axesWidget;
    vtkSmartPointer<vtkActor> m_plateActor;
    vtkSmartPointer<vtkActor> m_gridActor;
    vtkSmartPointer<vtkActor> m_rimActor;
    std::unordered_map<Scene::PartId, PartRenderEntry> m_partActors;
    std::unordered_map<Scene::PartId, SupportRenderEntry> m_supportActors;

    bool m_globalSupportsVisible = true;
    bool m_darkTheme = true;
    SupportDisplayStyle m_supportStyle = SupportDisplayStyle::Translucent;
    double m_supportOpacity = 0.72;
    QStringList m_acceptedExtensions{QStringLiteral("stl")};
};

} // namespace Infrastructure
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_VTK_BUILDPLATEVIEWPORT_HPP
