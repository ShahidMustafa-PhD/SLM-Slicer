#include "BuildPlateViewport.hpp"

#include <QDragEnterEvent>
#include <QFileInfo>
#include <QMimeData>
#include <QUrl>
#include <QUndoStack>

#include <vtkAxesActor.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkDiskSource.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkMatrix4x4.h>
#include <vtkNew.h>
#include <vtkOrientationMarkerWidget.h>
#include <vtkOutlineFilter.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkTextActor.h>

#include <algorithm>
#include <cmath>

namespace MarcSLM {
namespace Infrastructure {

BuildPlateViewport::BuildPlateViewport(Scene::BuildPlateScene* scene,
                                       QUndoStack* undoStack,
                                       QWidget* parent)
    : QVTKOpenGLNativeWidget(parent)
    , m_scene(scene)
    , m_undoStack(undoStack)
    , m_sceneRenderer(vtkSmartPointer<vtkRenderer>::New())
    , m_gizmoRenderer(vtkSmartPointer<vtkRenderer>::New())
{
    setAcceptDrops(true);
    setFocusPolicy(Qt::StrongFocus);

    auto renderWindow = vtkSmartPointer<vtkGenericOpenGLRenderWindow>::New();
    renderWindow->SetNumberOfLayers(2);
    m_sceneRenderer->SetLayer(0);
    m_sceneRenderer->GradientBackgroundOn();
    m_sceneRenderer->SetBackground(0.043, 0.067, 0.125);
    m_sceneRenderer->SetBackground2(0.118, 0.165, 0.243);
    m_sceneRenderer->AutomaticLightCreationOn();
    renderWindow->AddRenderer(m_sceneRenderer);

    m_gizmoRenderer->SetLayer(1);
    m_gizmoRenderer->SetActiveCamera(m_sceneRenderer->GetActiveCamera());
    m_gizmoRenderer->SetInteractive(false);
    m_gizmoRenderer->SetPreserveDepthBuffer(false);
    m_gizmoRenderer->SetBackgroundAlpha(0.0);
    renderWindow->AddRenderer(m_gizmoRenderer);
    setRenderWindow(renderWindow);

    m_gizmoManager = std::make_unique<TransformGizmoManager>(m_gizmoRenderer);
    m_interactorStyle = vtkSmartPointer<BuildPlateInteractorStyle>::New();
    m_interactorStyle->configure(m_scene, m_sceneRenderer, m_gizmoRenderer, m_gizmoManager.get());
    m_interactorStyle->setActorToPartCallback(
        [this](vtkActor* actor) { return partIdForActor(actor); });
    m_interactorStyle->setCursorHintCallback(
        [this](bool hover, bool dragging, bool layFlat) { setCursorHint(hover, dragging, layFlat); });
    m_interactorStyle->setWorldCoordCallback(
        [this](double x, double y, double z) { emit worldCoordinateChanged(x, y, z); });
    m_interactorStyle->setFocusPartCallback(
        [this](Scene::PartId id) { focusPart(id); });
    interactor()->SetInteractorStyle(m_interactorStyle);

    createBuildPlateActors();

    auto axes = vtkSmartPointer<vtkAxesActor>::New();
    axes->SetTotalLength(1.0, 1.0, 1.0);
    axes->SetAxisLabels(true);
    m_axesWidget = vtkSmartPointer<vtkOrientationMarkerWidget>::New();
    m_axesWidget->SetOrientationMarker(axes);
    m_axesWidget->SetInteractor(interactor());
    m_axesWidget->SetViewport(0.78, 0.02, 0.98, 0.22);
    m_axesWidget->SetEnabled(1);
    m_axesWidget->InteractiveOn();

    if (m_scene) {
        connect(m_scene, &Scene::BuildPlateScene::partAdded, this, [this](int id) {
            addOrUpdatePart(id);
            addOrUpdateSupportActor(id);
        });
        connect(m_scene, &Scene::BuildPlateScene::partRemoved, this, [this](int id) {
            if (m_interactorStyle) {
                m_interactorStyle->cancelActiveInteraction();
            }
            removeSupportActor(id);
            removePartActor(id);
            updateSelectionVisuals();
            requestRender();
        });
        connect(m_scene, &Scene::BuildPlateScene::sceneCleared, this, [this]() {
            if (m_interactorStyle) {
                m_interactorStyle->cancelActiveInteraction();
            }
            for (auto& entry : m_supportActors) {
                m_sceneRenderer->RemoveActor(entry.second.actor);
            }
            m_supportActors.clear();
            for (auto& entry : m_partActors) {
                m_sceneRenderer->RemoveActor(entry.second.actor);
                m_sceneRenderer->RemoveActor(entry.second.outlineActor);
            }
            m_partActors.clear();
            if (m_gizmoManager) {
                m_gizmoManager->setVisible(false);
            }
            requestRender();
        });
        connect(m_scene, &Scene::BuildPlateScene::partTransformChanged, this, [this](int id) {
            addOrUpdatePart(id);
            addOrUpdateSupportActor(id);
            updateSelectionVisuals();
            requestRender();
        });
        connect(m_scene, &Scene::BuildPlateScene::partVisibilityChanged, this, [this](int id, bool) {
            addOrUpdatePart(id);
            addOrUpdateSupportActor(id);
            requestRender();
        });
        connect(m_scene, &Scene::BuildPlateScene::partSupportChanged, this, [this](int id) {
            addOrUpdateSupportActor(id);
            requestRender();
        });
        connect(m_scene, &Scene::BuildPlateScene::selectionChanged, this, [this](const QList<int>&) {
            updateSelectionVisuals();
            requestRender();
        });
        connect(m_scene, &Scene::BuildPlateScene::validationChanged, this, [this]() {
            updateAllParts();
            requestRender();
        });
        connect(m_scene, &Scene::BuildPlateScene::buildVolumeChanged, this, [this](double, double) {
            createBuildPlateActors();
            requestRender();
        });
        connect(m_scene, &Scene::BuildPlateScene::logMessage, this, &BuildPlateViewport::logMessage);
        for (const Scene::ScenePart* part : m_scene->allPartsOrdered()) {
            addOrUpdatePart(part->id);
            addOrUpdateSupportActor(part->id);
        }
    }

    setCameraPreset(CameraPreset::Isometric);
}

BuildPlateViewport::~BuildPlateViewport() {
    if (m_interactorStyle) {
        m_interactorStyle->cancelActiveInteraction();
        m_interactorStyle->configure(nullptr, nullptr, nullptr, nullptr);
    }
    if (m_axesWidget) {
        m_axesWidget->SetEnabled(0);
        m_axesWidget->SetInteractor(nullptr);
    }
    if (interactor()) {
        interactor()->SetInteractorStyle(nullptr);
    }
    if (m_sceneRenderer) {
        for (auto& entry : m_supportActors) {
            m_sceneRenderer->RemoveActor(entry.second.actor);
        }
        for (auto& entry : m_partActors) {
            m_sceneRenderer->RemoveActor(entry.second.actor);
            m_sceneRenderer->RemoveActor(entry.second.outlineActor);
        }
        if (m_plateActor) m_sceneRenderer->RemoveActor(m_plateActor);
        if (m_gridActor) m_sceneRenderer->RemoveActor(m_gridActor);
        if (m_rimActor) m_sceneRenderer->RemoveActor(m_rimActor);
    }
    m_supportActors.clear();
    m_partActors.clear();
    m_gizmoManager.reset();
}

void BuildPlateViewport::createBuildPlateActors() {
    if (m_plateActor) {
        m_sceneRenderer->RemoveActor(m_plateActor);
    }
    if (m_gridActor) {
        m_sceneRenderer->RemoveActor(m_gridActor);
    }
    if (m_rimActor) {
        m_sceneRenderer->RemoveActor(m_rimActor);
    }

    const double radius = m_scene ? m_scene->plateRadius() : 100.0;
    const double height = m_scene ? m_scene->maxBuildHeight() : 200.0;
    auto disk = vtkSmartPointer<vtkDiskSource>::New();
    disk->SetInnerRadius(0.0);
    disk->SetOuterRadius(radius);
    disk->SetCircumferentialResolution(128);
    disk->SetRadialResolution(1);
    disk->Update();

    auto plateMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    plateMapper->SetInputConnection(disk->GetOutputPort());
    m_plateActor = vtkSmartPointer<vtkActor>::New();
    m_plateActor->SetMapper(plateMapper);
    if (m_darkTheme) {
        m_plateActor->GetProperty()->SetColor(0.15, 0.20, 0.28);
        m_plateActor->GetProperty()->SetAmbient(0.46);
        m_plateActor->GetProperty()->SetDiffuse(0.44);
        m_plateActor->GetProperty()->SetSpecular(0.18);
        m_plateActor->GetProperty()->SetSpecularPower(22.0);
    } else {
        m_plateActor->GetProperty()->SetColor(0.84, 0.87, 0.91);
        m_plateActor->GetProperty()->SetAmbient(0.64);
        m_plateActor->GetProperty()->SetDiffuse(0.32);
        m_plateActor->GetProperty()->SetSpecular(0.18);
        m_plateActor->GetProperty()->SetSpecularPower(20.0);
    }
    m_plateActor->SetPickable(false);
    m_sceneRenderer->AddActor(m_plateActor);

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();
    auto addLine = [&points, &lines](double x0, double y0, double z0,
                                     double x1, double y1, double z1) {
        const vtkIdType a = points->InsertNextPoint(x0, y0, z0);
        const vtkIdType b = points->InsertNextPoint(x1, y1, z1);
        vtkIdType ids[2] = {a, b};
        lines->InsertNextCell(2, ids);
    };
    const double gridStep = 10.0;
    for (double offset = -radius; offset <= radius + 1e-6; offset += gridStep) {
        const double half = std::sqrt(std::max(0.0, radius * radius - offset * offset));
        addLine(offset, -half, 0.08, offset, half, 0.08);
        addLine(-half, offset, 0.08, half, offset, 0.08);
    }
    auto addCircle = [&addLine](double r, double z) {
        constexpr int segments = 128;
        for (int i = 0; i < segments; ++i) {
            const double a0 = 2.0 * 3.14159265358979323846 * i / segments;
            const double a1 = 2.0 * 3.14159265358979323846 * (i + 1) / segments;
            addLine(r * std::cos(a0), r * std::sin(a0), z,
                    r * std::cos(a1), r * std::sin(a1), z);
        }
    };
    for (double r = 20.0; r < radius; r += 20.0) {
        addCircle(r, 0.08);
    }
    for (int i = 0; i < 8; ++i) {
        const double a = 2.0 * 3.14159265358979323846 * i / 8.0;
        addLine(radius * std::cos(a), radius * std::sin(a), 0.08,
                radius * std::cos(a), radius * std::sin(a), height);
    }

    auto grid = vtkSmartPointer<vtkPolyData>::New();
    grid->SetPoints(points);
    grid->SetLines(lines);
    auto gridMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    gridMapper->SetInputData(grid);
    m_gridActor = vtkSmartPointer<vtkActor>::New();
    m_gridActor->SetMapper(gridMapper);
    if (m_darkTheme) {
        m_gridActor->GetProperty()->SetColor(0.28, 0.40, 0.54);
        m_gridActor->GetProperty()->SetOpacity(0.68);
    } else {
        m_gridActor->GetProperty()->SetColor(0.50, 0.57, 0.65);
        m_gridActor->GetProperty()->SetOpacity(0.78);
    }
    m_gridActor->GetProperty()->SetLineWidth(1.0);
    m_gridActor->GetProperty()->SetLighting(false);
    m_gridActor->SetPickable(false);
    m_sceneRenderer->AddActor(m_gridActor);

    // Accent build-volume circular boundary rings (Z = 0.12 & Z = maxBuildHeight)
    auto rimPts = vtkSmartPointer<vtkPoints>::New();
    auto rimLines = vtkSmartPointer<vtkCellArray>::New();
    auto addRimCircle = [&rimPts, &rimLines](double r, double z) {
        constexpr int segments = 128;
        for (int i = 0; i < segments; ++i) {
            const double a0 = 2.0 * 3.14159265358979323846 * i / segments;
            const double a1 = 2.0 * 3.14159265358979323846 * (i + 1) / segments;
            const vtkIdType p0 = rimPts->InsertNextPoint(r * std::cos(a0), r * std::sin(a0), z);
            const vtkIdType p1 = rimPts->InsertNextPoint(r * std::cos(a1), r * std::sin(a1), z);
            vtkIdType ids[2] = {p0, p1};
            rimLines->InsertNextCell(2, ids);
        }
    };
    addRimCircle(radius, 0.12);
    addRimCircle(radius, height);

    auto rimPoly = vtkSmartPointer<vtkPolyData>::New();
    rimPoly->SetPoints(rimPts);
    rimPoly->SetLines(rimLines);
    auto rimMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    rimMapper->SetInputData(rimPoly);
    m_rimActor = vtkSmartPointer<vtkActor>::New();
    m_rimActor->SetMapper(rimMapper);
    m_rimActor->GetProperty()->SetLighting(false);
    m_rimActor->GetProperty()->SetLineWidth(1.8f);
    if (m_darkTheme) {
        m_rimActor->GetProperty()->SetColor(0.22, 0.72, 0.96);
        m_rimActor->GetProperty()->SetOpacity(0.85);
    } else {
        m_rimActor->GetProperty()->SetColor(0.15, 0.42, 0.82);
        m_rimActor->GetProperty()->SetOpacity(0.85);
    }
    m_rimActor->SetPickable(false);
    m_sceneRenderer->AddActor(m_rimActor);
}

void BuildPlateViewport::addOrUpdatePart(Scene::PartId id) {
    if (!m_scene) {
        return;
    }
    const Scene::ScenePart* part = m_scene->part(id);
    if (!part || !part->mesh) {
        removePartActor(id);
        return;
    }

    auto found = m_partActors.find(id);
    if (found == m_partActors.end()) {
        PartRenderEntry entry;
        entry.mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        entry.mapper->SetInputData(part->mesh);
        entry.actor = vtkSmartPointer<vtkActor>::New();
        entry.actor->SetMapper(entry.mapper);
        entry.matrix = vtkSmartPointer<vtkMatrix4x4>::New();
        entry.outlineFilter = vtkSmartPointer<vtkOutlineFilter>::New();
        entry.outlineFilter->SetInputData(part->mesh);
        entry.outlineMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        entry.outlineMapper->SetInputConnection(entry.outlineFilter->GetOutputPort());
        entry.outlineActor = vtkSmartPointer<vtkActor>::New();
        entry.outlineActor->SetMapper(entry.outlineMapper);
        entry.outlineActor->GetProperty()->SetRepresentationToWireframe();
        entry.outlineActor->GetProperty()->SetLineWidth(2.0);
        entry.outlineActor->SetPickable(false);
        found = m_partActors.emplace(id, std::move(entry)).first;
        m_sceneRenderer->AddActor(found->second.actor);
        m_sceneRenderer->AddActor(found->second.outlineActor);
    }

    PartRenderEntry& entry = found->second;
    if (entry.mapper->GetInput() != part->mesh.GetPointer()) {
        entry.mapper->SetInputData(part->mesh);
        entry.outlineFilter->SetInputData(part->mesh);
    }
    const Scene::Mat4 matrix = Scene::TransformMath::toWorldMatrix(part->transform, part->rawBounds.center());
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            entry.matrix->SetElement(row, col, matrix[row * 4 + col]);
        }
    }
    entry.actor->SetUserMatrix(entry.matrix);
    entry.outlineActor->SetUserMatrix(entry.matrix);
    entry.actor->SetVisibility(part->visible ? 1 : 0);

    const bool warning = part->validation.hasWarning();
    const bool selected = m_scene->isSelected(id);
    if (warning) {
        // Out-of-bounds / colliding alert priority: red
        entry.actor->GetProperty()->SetColor(0.90, 0.28, 0.24);
        entry.outlineActor->GetProperty()->SetColor(1.0, 0.18, 0.12);
    } else if (selected) {
        // Selected part: crisp CAD blue
        entry.actor->GetProperty()->SetColor(0.25, 0.68, 0.95);
        entry.outlineActor->GetProperty()->SetColor(0.15, 0.82, 1.0);
    } else {
        // Unselected valid part: balanced industrial emerald/sage green for crisp contrast on plate
        entry.actor->GetProperty()->SetColor(0.22, 0.66, 0.42);
        entry.outlineActor->GetProperty()->SetColor(0.16, 0.56, 0.34);
    }
    entry.actor->GetProperty()->SetAmbient(0.22);
    entry.actor->GetProperty()->SetDiffuse(0.72);
    entry.actor->GetProperty()->SetSpecular(0.30);
    entry.actor->GetProperty()->SetSpecularPower(32.0);
    entry.outlineActor->SetVisibility(part->visible && (warning || selected) ? 1 : 0);
}

void BuildPlateViewport::addOrUpdateSupportActor(Scene::PartId id) {
    if (!m_scene) {
        return;
    }
    const Scene::ScenePart* part = m_scene->part(id);
    if (!part || !part->support.mesh || part->support.state == Scene::PartSupportState::None) {
        removeSupportActor(id);
        return;
    }

    auto found = m_supportActors.find(id);
    if (found == m_supportActors.end()) {
        SupportRenderEntry entry;
        entry.mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        entry.actor = vtkSmartPointer<vtkActor>::New();
        entry.actor->SetMapper(entry.mapper);
        // Subordinate to parent part: NEVER pickable so clicking selects/drags the part, not supports!
        entry.actor->SetPickable(false);
        entry.localToWorldMatrix = vtkSmartPointer<vtkMatrix4x4>::New();
        entry.localToWorldMatrix->Identity();
        found = m_supportActors.emplace(id, std::move(entry)).first;
        m_sceneRenderer->AddActor(found->second.actor);
    }

    SupportRenderEntry& entry = found->second;
    entry.mapper->SetInputData(part->support.mesh);
    entry.mapper->Modified();

    // Zero Double-Transformation Guarantee:
    // V2 build-plate world support meshes (MARC_COORD_BUILD_PLATE_WORLD) already incorporate
    // the part's (xpos, ypos, zpos, roll, pitch, yaw) and ALWAYS render with an identity transform.
    if (part->support.coordinateFrame == MARC_COORD_BUILD_PLATE_WORLD) {
        entry.actor->SetUserMatrix(nullptr);
    } else {
        const Scene::Mat4 m = Scene::TransformMath::toWorldMatrix(part->transform, part->rawBounds.center());
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                entry.localToWorldMatrix->SetElement(r, c, m[r * 4 + c]);
            }
        }
        entry.actor->SetUserMatrix(entry.localToWorldMatrix);
    }

    vtkProperty* prop = entry.actor->GetProperty();
    const bool isStale = (part->support.state == Scene::PartSupportState::Stale);

    if (m_supportStyle == SupportDisplayStyle::Wireframe) {
        prop->SetRepresentationToWireframe();
        prop->SetLineWidth(1.1f);
    } else {
        prop->SetRepresentationToSurface();
    }

    if (isStale) {
        // Dimmed desaturated amber-slate indicates misaligned/outdated supports after part move/rotate
        prop->SetColor(0.58, 0.54, 0.48);
        prop->SetOpacity(std::clamp(m_supportOpacity * 0.35, 0.15, 0.32));
        prop->SetAmbient(0.35);
        prop->SetDiffuse(0.50);
        prop->SetSpecular(0.05);
    } else {
        // Fresh DMLS support material: warm metallic amber/gold contrasting clearly against part colors
        prop->SetColor(0.88, 0.58, 0.16);
        const double targetOpacity = (m_supportStyle == SupportDisplayStyle::Solid)
                                         ? 1.0
                                         : m_supportOpacity;
        prop->SetOpacity(targetOpacity);
        prop->SetAmbient(0.25);
        prop->SetDiffuse(0.72);
        prop->SetSpecular(0.20);
        prop->SetSpecularPower(22.0);
    }

    const bool shouldShow = m_globalSupportsVisible && part->visible && part->support.visible;
    entry.actor->SetVisibility(shouldShow ? 1 : 0);
}

void BuildPlateViewport::updateAllParts() {
    if (!m_scene) {
        return;
    }
    for (const Scene::ScenePart* part : m_scene->allPartsOrdered()) {
        addOrUpdatePart(part->id);
    }
}

void BuildPlateViewport::updateAllSupports() {
    if (!m_scene) {
        return;
    }
    for (const Scene::ScenePart* part : m_scene->allPartsOrdered()) {
        addOrUpdateSupportActor(part->id);
    }
}

void BuildPlateViewport::updateSelectionVisuals() {
    if (!m_scene) {
        return;
    }
    updateAllParts();
    Scene::Aabb3 bounds{};
    const bool hasSelection = m_scene->selectionWorldBounds(bounds);
    const auto state = m_interactorStyle->currentState();
    const bool dragging = state == BuildPlateInteractorStyle::State::DragTranslate ||
                          state == BuildPlateInteractorStyle::State::DragRotate;
    if (!dragging) {
        m_gizmoManager->setCenter(hasSelection ? bounds.center() : Scene::Vec3{0.0, 0.0, 0.0});
    }
    m_gizmoManager->setVisible(hasSelection);
}

void BuildPlateViewport::removePartActor(Scene::PartId id) {
    const auto found = m_partActors.find(id);
    if (found == m_partActors.end()) {
        return;
    }
    m_sceneRenderer->RemoveActor(found->second.actor);
    m_sceneRenderer->RemoveActor(found->second.outlineActor);
    m_partActors.erase(found);
}

void BuildPlateViewport::removeSupportActor(Scene::PartId id) {
    const auto found = m_supportActors.find(id);
    if (found == m_supportActors.end()) {
        return;
    }
    m_sceneRenderer->RemoveActor(found->second.actor);
    m_supportActors.erase(found);
}

void BuildPlateViewport::setGlobalSupportsVisible(bool visible) {
    if (m_globalSupportsVisible == visible) {
        return;
    }
    m_globalSupportsVisible = visible;
    updateAllSupports();
    requestRender();
}

void BuildPlateViewport::setSupportDisplayStyle(SupportDisplayStyle style) {
    if (m_supportStyle == style) {
        return;
    }
    m_supportStyle = style;
    updateAllSupports();
    requestRender();
}

void BuildPlateViewport::setSupportOpacity(double opacity) {
    const double clamped = std::clamp(opacity, 0.10, 1.0);
    if (std::abs(m_supportOpacity - clamped) < 1e-4) {
        return;
    }
    m_supportOpacity = clamped;
    updateAllSupports();
    requestRender();
}

void BuildPlateViewport::applyVisualTheme(bool darkTheme) {
    m_darkTheme = darkTheme;
    if (m_sceneRenderer) {
        m_sceneRenderer->GradientBackgroundOn();
        if (m_darkTheme) {
            m_sceneRenderer->SetBackground(0.043, 0.067, 0.125);
            m_sceneRenderer->SetBackground2(0.118, 0.165, 0.243);
        } else {
            m_sceneRenderer->SetBackground(0.84, 0.88, 0.93);
            m_sceneRenderer->SetBackground2(0.96, 0.98, 1.00);
        }
    }
    createBuildPlateActors();
    requestRender();
}

void BuildPlateViewport::requestRender() {
    if (renderWindow()) {
        renderWindow()->Render();
    }
}

void BuildPlateViewport::setMode(GizmoMode mode) {
    m_gizmoManager->setMode(mode);
    if (m_interactorStyle && mode == GizmoMode::LayFlat) {
        m_interactorStyle->cancelActiveInteraction();
    }
    emit gizmoModeChanged(mode);
    requestRender();
}

GizmoMode BuildPlateViewport::mode() const noexcept {
    return m_gizmoManager ? m_gizmoManager->mode() : GizmoMode::Select;
}

void BuildPlateViewport::setCameraPreset(CameraPreset preset) {
    if (!m_sceneRenderer) {
        return;
    }
    vtkCamera* camera = m_sceneRenderer->GetActiveCamera();
    Scene::Aabb3 bounds{};
    const Scene::Vec3 center = m_scene && m_scene->selectionWorldBounds(bounds)
                                   ? bounds.center()
                                   : Scene::Vec3{0.0, 0.0, 0.0};
    const double distance = std::max(320.0, (m_scene ? m_scene->maxBuildHeight() : 200.0) * 2.2);
    Scene::Vec3 direction{1.0, -1.0, 0.85};
    switch (preset) {
    case CameraPreset::Top: direction = {0.0, 0.0, 1.0}; break;
    case CameraPreset::Front: direction = {0.0, -1.0, 0.0}; break;
    case CameraPreset::Back: direction = {0.0, 1.0, 0.0}; break;
    case CameraPreset::Left: direction = {-1.0, 0.0, 0.0}; break;
    case CameraPreset::Right: direction = {1.0, 0.0, 0.0}; break;
    case CameraPreset::Isometric: break;
    }
    const double length = std::sqrt(direction[0] * direction[0] +
                                    direction[1] * direction[1] +
                                    direction[2] * direction[2]);
    camera->SetFocalPoint(center.data());
    camera->SetPosition(center[0] + distance * direction[0] / length,
                        center[1] + distance * direction[1] / length,
                        center[2] + distance * direction[2] / length);
    if (preset == CameraPreset::Top) {
        camera->SetViewUp(0.0, 1.0, 0.0);
    } else {
        camera->SetViewUp(0.0, 0.0, 1.0);
    }
    camera->SetParallelProjection(false);
    m_sceneRenderer->ResetCameraClippingRange();
    m_gizmoManager->updateScreenScale();
    requestRender();
}

void BuildPlateViewport::fitAll() {
    if (m_sceneRenderer) {
        m_sceneRenderer->ResetCamera();
        m_sceneRenderer->ResetCameraClippingRange();
        if (m_gizmoManager) {
            m_gizmoManager->updateScreenScale();
        }
        requestRender();
    }
}

void BuildPlateViewport::focusPart(Scene::PartId id) {
    if (!m_scene || !m_sceneRenderer) {
        return;
    }
    const Scene::ScenePart* part = m_scene->part(id);
    if (!part) {
        return;
    }
    vtkCamera* camera = m_sceneRenderer->GetActiveCamera();
    const double focal[3] = {part->worldBounds.center()[0],
                             part->worldBounds.center()[1],
                             part->worldBounds.center()[2]};
    const double current[3] = {camera->GetPosition()[0], camera->GetPosition()[1], camera->GetPosition()[2]};
    const double delta[3] = {focal[0] - camera->GetFocalPoint()[0],
                             focal[1] - camera->GetFocalPoint()[1],
                             focal[2] - camera->GetFocalPoint()[2]};
    camera->SetFocalPoint(focal);
    camera->SetPosition(current[0] + delta[0], current[1] + delta[1], current[2] + delta[2]);
    m_sceneRenderer->ResetCameraClippingRange();
    if (m_gizmoManager) {
        m_gizmoManager->updateScreenScale();
    }
    requestRender();
}

void BuildPlateViewport::importFiles(const QStringList& paths) {
    emit filesDropped(paths);
}

void BuildPlateViewport::setHudBannerText(const QString& text) {
    m_gizmoManager->setHudBannerText(text.toStdString());
    requestRender();
}

Scene::PartId BuildPlateViewport::partIdForActor(vtkActor* actor) const {
    for (const auto& entry : m_partActors) {
        if (entry.second.actor == actor) {
            return entry.first;
        }
    }
    return -1;
}

void BuildPlateViewport::setCommitTransformsCallback(CommitTransformsCallback callback) {
    m_interactorStyle->setCommitTransformsCallback(std::move(callback));
}

void BuildPlateViewport::setLayFlatCallback(LayFlatCallback callback) {
    m_interactorStyle->setLayFlatCallback(std::move(callback));
}

void BuildPlateViewport::setCursorHint(bool overGizmo, bool dragging, bool layFlatMode) {
    if (layFlatMode) {
        setCursor(Qt::CrossCursor);
    } else if (dragging || overGizmo) {
        setCursor(dragging ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
    } else {
        unsetCursor();
    }
}

void BuildPlateViewport::setAcceptedExtensions(const QStringList& extensions) {
    m_acceptedExtensions.clear();
    for (const QString& ext : extensions) {
        QString cleaned = ext.trimmed().toLower();
        while (cleaned.startsWith(QLatin1Char('.'))) {
            cleaned.remove(0, 1);
        }
        if (!cleaned.isEmpty() && !m_acceptedExtensions.contains(cleaned)) {
            m_acceptedExtensions.push_back(cleaned);
        }
    }
    if (m_acceptedExtensions.isEmpty()) {
        m_acceptedExtensions.push_back(QStringLiteral("stl"));
    }
}

bool BuildPlateViewport::isAcceptedDropFile(const QString& localPath) const {
    const QFileInfo fi(localPath);
    if (!fi.exists() || !fi.isFile()) {
        return false;
    }
    const QString lowerName = fi.fileName().toLower();
    for (const QString& ext : m_acceptedExtensions) {
        if (lowerName.endsWith(QLatin1Char('.') + ext)) {
            return true;
        }
    }
    return false;
}

void BuildPlateViewport::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        for (const QUrl& url : event->mimeData()->urls()) {
            if (isAcceptedDropFile(url.toLocalFile())) {
                event->acceptProposedAction();
                return;
            }
        }
    }
    event->ignore();
}

void BuildPlateViewport::dropEvent(QDropEvent* event) {
    QStringList paths;
    for (const QUrl& url : event->mimeData()->urls()) {
        const QString path = url.toLocalFile();
        if (isAcceptedDropFile(path)) {
            paths.push_back(path);
        }
    }
    if (paths.isEmpty()) {
        event->ignore();
        return;
    }
    emit filesDropped(paths);
    event->acceptProposedAction();
}

void BuildPlateViewport::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Space) {
        fitAll();
        event->accept();
        return;
    }
    QVTKOpenGLNativeWidget::keyPressEvent(event);
}

} // namespace Infrastructure
} // namespace MarcSLM
