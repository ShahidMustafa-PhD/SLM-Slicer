#include "TransformInspectorWidget.hpp"

#include "../commands/SceneCommands.hpp"
#include "../../core/scene/TransformMath.hpp"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QUndoStack>

#include <cmath>

namespace MarcSLM {
namespace Presentation {

TransformInspectorWidget::TransformInspectorWidget(Scene::BuildPlateScene* scene,
                                                   QUndoStack* undoStack,
                                                   QWidget* parent)
    : QWidget(parent)
    , m_scene(scene)
    , m_undoStack(undoStack)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    m_selectionHint = new QLabel(this);
    m_selectionHint->setWordWrap(true);
    layout->addWidget(m_selectionHint);

    auto* form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setHorizontalSpacing(8);
    form->setVerticalSpacing(4);
    const std::array<QString, 3> positionLabels = {tr("X (mm)"), tr("Y (mm)"), tr("Z (mm)")};
    const std::array<QString, 3> rotationLabels = {tr("Rx (deg)"), tr("Ry (deg)"), tr("Rz (deg)")};

    for (int axis = 0; axis < 3; ++axis) {
        auto* row = new QWidget(this);
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        auto* spin = new QDoubleSpinBox(row);
        spin->setRange(-500.0, 500.0);
        spin->setDecimals(2);
        spin->setSingleStep(0.1);
        m_position[axis] = spin;
        rowLayout->addWidget(spin, 1);
        form->addRow(positionLabels[axis], row);
        connect(spin, &QDoubleSpinBox::editingFinished, this, [this, axis]() { commitPosition(axis); });
    }

    for (int axis = 0; axis < 3; ++axis) {
        auto* row = new QWidget(this);
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        auto* spin = new QDoubleSpinBox(row);
        spin->setRange(-180.0, 180.0);
        spin->setDecimals(1);
        spin->setSingleStep(1.0);
        m_rotation[axis] = spin;
        rowLayout->addWidget(spin, 1);
        const std::array<double, 4> steps = {-90.0, -45.0, 45.0, 90.0};
        for (double step : steps) {
            auto* button = new QPushButton(QString::number(step, 'f', 0), row);
            button->setMaximumWidth(38);
            rowLayout->addWidget(button);
            connect(button, &QPushButton::clicked, this, [this, axis, step]() {
                applyQuickRotation(axis, step);
            });
        }
        form->addRow(rotationLabels[axis], row);
        connect(spin, &QDoubleSpinBox::editingFinished, this, &TransformInspectorWidget::commitRotation);
    }

    auto* liftRow = new QWidget(this);
    auto* liftLayout = new QHBoxLayout(liftRow);
    liftLayout->setContentsMargins(0, 0, 0, 0);
    m_zLift = new QDoubleSpinBox(liftRow);
    m_zLift->setRange(0.0, 50.0);
    m_zLift->setDecimals(2);
    m_zLift->setSingleStep(0.1);
    liftLayout->addWidget(m_zLift);
    form->addRow(tr("Support Z-Lift (mm)"), liftRow);
    connect(m_zLift, &QDoubleSpinBox::editingFinished, this, &TransformInspectorWidget::commitZLift);
    layout->addLayout(form);

    auto* actions = new QHBoxLayout();
    auto* dropButton = new QPushButton(tr("Drop to Plate"), this);
    auto* centerButton = new QPushButton(tr("Center"), this);
    auto* resetButton = new QPushButton(tr("Reset Orientation"), this);
    actions->addWidget(dropButton);
    actions->addWidget(centerButton);
    actions->addWidget(resetButton);
    layout->addLayout(actions);
    connect(dropButton, &QPushButton::clicked, this, [this]() {
        const auto id = selectedId();
        const auto* part = m_scene ? m_scene->part(id) : nullptr;
        if (part) applySingleTransform(m_scene->computeDroppedToPlateTransform(id, part->transform), tr("Drop to Plate"));
    });
    connect(centerButton, &QPushButton::clicked, this, [this]() {
        const auto id = selectedId();
        const auto* part = m_scene ? m_scene->part(id) : nullptr;
        if (part) applySingleTransform(m_scene->computeCenteredOnPlateTransform(id, part->transform), tr("Center on Plate"));
    });
    connect(resetButton, &QPushButton::clicked, this, [this]() {
        const auto id = selectedId();
        const auto* part = m_scene ? m_scene->part(id) : nullptr;
        if (!part) return;
        Scene::PartTransform next = part->transform;
        next.rotationQuat = Scene::TransformMath::identityQuat();
        applySingleTransform(m_scene->computeDroppedToPlateTransform(id, next), tr("Reset Orientation"));
    });

    m_metrics = new QLabel(this);
    m_metrics->setWordWrap(true);
    layout->addWidget(m_metrics);
    layout->addStretch();

    if (m_scene) {
        connect(m_scene, &Scene::BuildPlateScene::selectionChanged, this, [this](const QList<int>&) { refresh(); });
        connect(m_scene, &Scene::BuildPlateScene::partTransformChanged, this, [this](int) { refresh(); });
        connect(m_scene, &Scene::BuildPlateScene::partRemoved, this, [this](int) { refresh(); });
        connect(m_scene, &Scene::BuildPlateScene::sceneCleared, this, &TransformInspectorWidget::refresh);
        connect(m_scene, &Scene::BuildPlateScene::validationChanged, this, &TransformInspectorWidget::refresh);
    }
    refresh();
}

Scene::PartId TransformInspectorWidget::selectedId() const {
    return m_scene && m_scene->selectedPartIds().size() == 1
               ? m_scene->selectedPartIds().front()
               : -1;
}

void TransformInspectorWidget::refresh() {
    m_refreshing = true;
    const Scene::PartId id = selectedId();
    const Scene::ScenePart* part = m_scene ? m_scene->part(id) : nullptr;
    const bool enabled = part != nullptr;
    m_selectionHint->setText(enabled ? tr("Selected: %1").arg(part->name)
                                     : tr("Select one part to edit its transform."));
    for (auto* control : m_position) control->setEnabled(enabled);
    for (auto* control : m_rotation) control->setEnabled(enabled);
    m_zLift->setEnabled(enabled);

    if (part) {
        const Scene::Vec3 angles = Scene::TransformMath::toExtrinsicXYZDeg(part->transform.rotationQuat);
        for (int axis = 0; axis < 3; ++axis) {
            const QSignalBlocker positionBlocker(m_position[axis]);
            const QSignalBlocker rotationBlocker(m_rotation[axis]);
            m_position[axis]->setValue(part->transform.translation[axis]);
            m_rotation[axis]->setValue(angles[axis]);
        }
        const QSignalBlocker liftBlocker(m_zLift);
        m_zLift->setValue(part->transform.zLift);
        const Scene::Vec3 size = part->worldBounds.size();
        const QString status = part->validation.hasWarning()
                                   ? m_scene->validationSummaryText()
                                   : tr("OK");
        m_metrics->setText(tr("Bounds: %1 x %2 x %3 mm\nTriangles: %4\nVolume: %5 cm^3\nStatus: %6")
                               .arg(size[0], 0, 'f', 2)
                               .arg(size[1], 0, 'f', 2)
                               .arg(size[2], 0, 'f', 2)
                               .arg(part->triangleCount)
                               .arg(part->volumeMm3 / 1000.0, 0, 'f', 3)
                               .arg(status));
    } else {
        m_metrics->clear();
    }
    m_refreshing = false;
}

void TransformInspectorWidget::applySingleTransform(const Scene::PartTransform& transform,
                                                    const QString& text,
                                                    bool mergeable) {
    if (!m_scene || !m_undoStack) return;
    const Scene::PartId id = selectedId();
    const Scene::ScenePart* part = m_scene->part(id);
    if (!part || part->transform.approximatelyEquals(transform)) return;
    std::vector<std::pair<Scene::PartId, Scene::PartTransform>> before{{id, part->transform}};
    std::vector<std::pair<Scene::PartId, Scene::PartTransform>> after{{id, transform}};
    m_undoStack->push(new TransformPartsCommand(
        m_scene, std::move(before), std::move(after), text, false, mergeable));
}

void TransformInspectorWidget::commitPosition(int axis) {
    if (m_refreshing) return;
    const Scene::PartId id = selectedId();
    const Scene::ScenePart* part = m_scene ? m_scene->part(id) : nullptr;
    if (!part) return;
    Scene::PartTransform next = part->transform;
    next.translation[axis] = m_position[axis]->value();
    applySingleTransform(next, tr("Set Position"), true);
}

void TransformInspectorWidget::commitRotation() {
    if (m_refreshing) return;
    const Scene::PartId id = selectedId();
    const Scene::ScenePart* part = m_scene ? m_scene->part(id) : nullptr;
    if (!part) return;
    Scene::PartTransform next = part->transform;
    next.rotationQuat = Scene::TransformMath::fromExtrinsicXYZDeg(
        m_rotation[0]->value(), m_rotation[1]->value(), m_rotation[2]->value());
    applySingleTransform(next, tr("Set Rotation"), true);
}

void TransformInspectorWidget::commitZLift() {
    if (m_refreshing) return;
    const Scene::PartId id = selectedId();
    const Scene::ScenePart* part = m_scene ? m_scene->part(id) : nullptr;
    if (!part) return;
    Scene::PartTransform next = part->transform;
    next.zLift = m_zLift->value();
    next = m_scene->computeDroppedToPlateTransform(id, next);
    applySingleTransform(next, tr("Set Support Z-Lift"));
}

void TransformInspectorWidget::applyQuickRotation(int axis, double degrees) {
    const Scene::PartId id = selectedId();
    const Scene::ScenePart* part = m_scene ? m_scene->part(id) : nullptr;
    if (!part) return;
    const Scene::Vec3 unitAxis = axis == 0 ? Scene::Vec3{1.0, 0.0, 0.0}
                              : axis == 1 ? Scene::Vec3{0.0, 1.0, 0.0}
                                          : Scene::Vec3{0.0, 0.0, 1.0};
    Scene::PartTransform next = part->transform;
    const Scene::Quat delta = Scene::TransformMath::fromAxisAngle(
        unitAxis, Scene::TransformMath::degToRad(degrees));
    next.rotationQuat = Scene::TransformMath::multiplyQuat(delta, next.rotationQuat);
    applySingleTransform(next, tr("Rotate %1 deg").arg(degrees, 0, 'f', 0));
}

} // namespace Presentation
} // namespace MarcSLM
