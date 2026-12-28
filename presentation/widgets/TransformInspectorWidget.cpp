#include "TransformInspectorWidget.hpp"

#include "../commands/SceneCommands.hpp"
#include "../../core/io/MarcMeshIoContract.hpp"
#include "../../core/scene/TransformMath.hpp"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QUndoStack>

#include <algorithm>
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
    const std::array<QString, 3> positionLabels = {
        tr("Plate X (mm)"),
        tr("Plate Y (mm)"),
        tr("Z / Lift (mm)")
    };
    const std::array<QString, 3> positionTooltips = {
        tr("World X center of rotated part on build plate (0 = plate center); sent as GuiData.xpos"),
        tr("World Y center of rotated part on build plate (0 = plate center); sent as GuiData.ypos"),
        tr("Height of part bottom above Z=0 build plate (>= 0 mm); sent as authoritative GuiData.zpos")
    };
    const std::array<QString, 3> rotationLabels = {tr("Rx (deg)"), tr("Ry (deg)"), tr("Rz (deg)")};

    for (int axis = 0; axis < 3; ++axis) {
        auto* row = new QWidget(this);
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(4);
        auto* spin = new QDoubleSpinBox(row);
        if (axis < 2) {
            spin->setRange(-500.0, 500.0);
        } else {
            spin->setRange(0.0, 300.0); // Enforce zpos >= 0 above build plate
        }
        spin->setDecimals(2);
        spin->setSingleStep(0.5);
        spin->setToolTip(positionTooltips[axis]);
        m_position[axis] = spin;
        rowLayout->addWidget(spin, 1);

        form->addRow(positionLabels[axis], row);
        connect(spin, &QDoubleSpinBox::editingFinished,
                this, &TransformInspectorWidget::commitWorldPosition);
    }

    for (int axis = 0; axis < 3; ++axis) {
        auto* row = new QWidget(this);
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(3);
        auto* spin = new QDoubleSpinBox(row);
        spin->setRange(-180.0, 180.0);
        spin->setDecimals(1);
        spin->setSingleStep(1.0);
        m_rotation[axis] = spin;
        rowLayout->addWidget(spin, 1);
        const std::array<double, 4> steps = {-90.0, -45.0, 45.0, 90.0};
        for (double step : steps) {
            auto* button = new QPushButton(QString::number(step, 'f', 0), row);
            button->setMaximumWidth(36);
            rowLayout->addWidget(button);
            connect(button, &QPushButton::clicked, this, [this, axis, step]() {
                applyQuickRotation(axis, step);
            });
        }
        form->addRow(rotationLabels[axis], row);
        connect(spin, &QDoubleSpinBox::editingFinished, this, &TransformInspectorWidget::commitRotation);
    }

    layout->addLayout(form);

    auto* actions = new QHBoxLayout();
    actions->setSpacing(4);
    auto* dropButton = new QPushButton(tr("Seat Z=0"), this);
    dropButton->setToolTip(tr("Drop part directly onto build plate (Z = 0.00 mm)"));
    auto* centerButton = new QPushButton(tr("Center XY"), this);
    centerButton->setToolTip(tr("Center part at (X=0, Y=0) while preserving current Z lift"));
    auto* resetButton = new QPushButton(tr("Reset Rot"), this);
    resetButton->setToolTip(tr("Reset orientation to (0, 0, 0) while preserving current Z lift"));
    actions->addWidget(dropButton);
    actions->addWidget(centerButton);
    actions->addWidget(resetButton);
    layout->addLayout(actions);

    m_partParamsBtn = new QPushButton(tr("Edit Part DMLS Parameters..."), this);
    m_partParamsBtn->setObjectName(QStringLiteral("primaryApplyBtn"));
    m_partParamsBtn->setToolTip(
        tr("Assign custom scan, contour, laser style, and support parameters to the selected part(s) (Ctrl+P)"));
    layout->addWidget(m_partParamsBtn);
    connect(m_partParamsBtn, &QPushButton::clicked, this, [this]() {
        if (m_scene && !m_scene->selectedPartIds().isEmpty()) {
            emit editPartParametersRequested(m_scene->selectedPartIds());
        }
    });

    connect(dropButton, &QPushButton::clicked, this, &TransformInspectorWidget::seatSelectedOnPlate);
    connect(centerButton, &QPushButton::clicked, this, &TransformInspectorWidget::centerSelectedOnPlate);
    connect(resetButton, &QPushButton::clicked, this, &TransformInspectorWidget::resetSelectedOrientation);

    // ---- Source Format, Unit Scale & POV-Ray Axis Options (ABI v2.2) ----
    m_importOptsGroup = new QGroupBox(tr("Source Mesh Format && Units"), this);
    auto* impLay = new QVBoxLayout(m_importOptsGroup);
    impLay->setContentsMargins(8, 6, 8, 6);
    impLay->setSpacing(4);

    auto* impForm = new QFormLayout();
    impForm->setContentsMargins(0, 0, 0, 0);
    impForm->setHorizontalSpacing(6);
    impForm->setVerticalSpacing(4);

    m_sourceFormatLabel = new QLabel(tr("—"), m_importOptsGroup);
    impForm->addRow(tr("Format:"), m_sourceFormatLabel);

    auto* unitRow = new QWidget(m_importOptsGroup);
    auto* unitRowLay = new QHBoxLayout(unitRow);
    unitRowLay->setContentsMargins(0, 0, 0, 0);
    unitRowLay->setSpacing(4);

    m_unitPresetCombo = new QComboBox(unitRow);
    m_unitPresetCombo->addItem(tr("Auto (File / mm)"), 0.0);
    m_unitPresetCombo->addItem(tr("mm (x1.0)"), 1.0);
    m_unitPresetCombo->addItem(tr("cm (x10.0)"), 10.0);
    m_unitPresetCombo->addItem(tr("m (x1000.0)"), 1000.0);
    m_unitPresetCombo->addItem(tr("inch (x25.4)"), 25.4);
    m_unitPresetCombo->addItem(tr("Custom Factor"), -1.0);
    m_unitPresetCombo->setToolTip(tr("Physical unit-to-millimeter multiplier passed via MarcModelSpecV3::unit_scale_override"));
    unitRowLay->addWidget(m_unitPresetCombo, 1);

    m_unitCustomSpin = new QDoubleSpinBox(unitRow);
    m_unitCustomSpin->setRange(0.0001, 10000.0);
    m_unitCustomSpin->setDecimals(4);
    m_unitCustomSpin->setSingleStep(0.1);
    m_unitCustomSpin->setValue(1.0);
    m_unitCustomSpin->setVisible(false);
    m_unitCustomSpin->setToolTip(tr("Custom coordinate multiplier to convert source units into millimeters"));
    unitRowLay->addWidget(m_unitCustomSpin);
    impForm->addRow(tr("Units:"), unitRow);

    m_povAxisRow = new QWidget(m_importOptsGroup);
    auto* povRowLay = new QHBoxLayout(m_povAxisRow);
    povRowLay->setContentsMargins(0, 0, 0, 0);
    povRowLay->setSpacing(4);
    povRowLay->addWidget(new QLabel(tr("POV Axis:"), m_povAxisRow));
    m_povAxisCombo = new QComboBox(m_povAxisRow);
    m_povAxisCombo->addItem(tr("Preserve XYZ"), static_cast<int>(MARC_POV_AXIS_PRESERVE_XYZ));
    m_povAxisCombo->addItem(tr("LH Y-Up -> RH Z-Up"), static_cast<int>(MARC_POV_AXIS_LH_YUP_TO_RH_ZUP));
    m_povAxisCombo->setToolTip(tr("POV-Ray left-handed Y-up to Additive Manufacturing right-handed Z-up axis & winding conversion"));
    povRowLay->addWidget(m_povAxisCombo, 1);
    m_povAxisRow->setVisible(false);

    impLay->addLayout(impForm);
    impLay->addWidget(m_povAxisRow);

    m_applyImportOptsBtn = new QPushButton(tr("Apply Unit / Axis to Part"), m_importOptsGroup);
    m_applyImportOptsBtn->setEnabled(false);
    m_applyImportOptsBtn->setToolTip(tr("Regenerate 3D preview and update MarcModelSpecV3 options for this part"));
    impLay->addWidget(m_applyImportOptsBtn);
    layout->addWidget(m_importOptsGroup);

    connect(m_unitPresetCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        const double preset = m_unitPresetCombo->itemData(idx).toDouble();
        if (m_unitCustomSpin) {
            m_unitCustomSpin->setVisible(preset < 0.0);
        }
        updateImportOptionsApplyState();
    });
    connect(m_unitCustomSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) {
        updateImportOptionsApplyState();
    });
    connect(m_povAxisCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        updateImportOptionsApplyState();
    });
    connect(m_applyImportOptsBtn, &QPushButton::clicked, this, [this]() {
        const Scene::PartId id = selectedId();
        if (id > 0) {
            emit reimportPartOptionsRequested(id, selectedPovAxisValue(), selectedUnitScaleValue());
        }
    });

    m_metrics = new QLabel(this);
    m_metrics->setWordWrap(true);
    layout->addWidget(m_metrics);
    layout->addStretch();

    if (m_scene) {
        connect(m_scene, &Scene::BuildPlateScene::selectionChanged, this, [this](const QList<int>&) { refresh(); });
        connect(m_scene, &Scene::BuildPlateScene::partTransformChanged, this, [this](int) { refresh(); });
        connect(m_scene, &Scene::BuildPlateScene::partSupportChanged, this, [this](int) { refresh(); });
        connect(m_scene, &Scene::BuildPlateScene::partConfigChanged, this, [this](int) { refresh(); });
        connect(m_scene, &Scene::BuildPlateScene::globalConfigChanged, this, &TransformInspectorWidget::refresh);
        connect(m_scene, &Scene::BuildPlateScene::partRemoved, this, [this](int) { refresh(); });
        connect(m_scene, &Scene::BuildPlateScene::sceneCleared, this, &TransformInspectorWidget::refresh);
        connect(m_scene, &Scene::BuildPlateScene::validationChanged, this, &TransformInspectorWidget::refresh);
        connect(m_scene, &Scene::BuildPlateScene::buildVolumeChanged, this, [this](double, double) { refresh(); });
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
    const QList<Scene::PartId> selIds = m_scene ? m_scene->selectedPartIds() : QList<Scene::PartId>{};
    const Scene::PartId id = selectedId();
    const Scene::ScenePart* part = m_scene ? m_scene->part(id) : nullptr;
    const bool enabled = part != nullptr;
    if (m_partParamsBtn) {
        m_partParamsBtn->setEnabled(!selIds.isEmpty());
        if (selIds.size() > 1) {
            m_partParamsBtn->setText(tr("Edit Parameters for %1 Selected Parts...").arg(selIds.size()));
        } else if (part && part->hasCustomConfig()) {
            m_partParamsBtn->setText(tr("Part Parameters: Custom (%1 overrides)...").arg(part->customOverrideCount()));
        } else {
            m_partParamsBtn->setText(tr("Edit Part DMLS Parameters..."));
        }
    }
    m_selectionHint->setText(enabled
                                 ? tr("Selected: %1 (ID #%2)").arg(part->name).arg(part->id)
                                 : (selIds.size() > 1
                                        ? tr("%1 parts selected (batch parameter assignment ready).").arg(selIds.size())
                                        : tr("Select one part to edit its build-plate XYZ & orientation.")));
    for (auto* control : m_position) control->setEnabled(enabled);
    for (auto* control : m_rotation) control->setEnabled(enabled);
    if (m_importOptsGroup) {
        m_importOptsGroup->setEnabled(enabled && m_v22OptionsEnabled);
    }

    if (part && m_scene) {
        if (m_sourceFormatLabel) {
            const QString ext = QFileInfo(part->sourceFilePath).suffix().toLower();
            m_sourceFormatLabel->setText(
                QString("%1 (.%2)")
                    .arg(QString::fromUtf8(Core::Io::formatDisplayName(part->inputFormat)),
                         ext.isEmpty() ? QStringLiteral("mesh") : ext));
        }
        if (m_unitPresetCombo && m_unitCustomSpin) {
            const QSignalBlocker bPreset(m_unitPresetCombo);
            const QSignalBlocker bSpin(m_unitCustomSpin);
            const double scale = part->unitScaleOverride;
            int matchedIdx = -1;
            if (scale <= 0.0) {
                matchedIdx = 0;
            } else {
                for (int i = 1; i < m_unitPresetCombo->count() - 1; ++i) {
                    if (std::abs(m_unitPresetCombo->itemData(i).toDouble() - scale) < 1e-6) {
                        matchedIdx = i;
                        break;
                    }
                }
            }
            if (matchedIdx >= 0) {
                m_unitPresetCombo->setCurrentIndex(matchedIdx);
                m_unitCustomSpin->setVisible(false);
            } else {
                m_unitPresetCombo->setCurrentIndex(m_unitPresetCombo->count() - 1);
                m_unitCustomSpin->setValue(scale);
                m_unitCustomSpin->setVisible(true);
            }
        }
        if (m_povAxisRow && m_povAxisCombo) {
            const bool isPov = (part->inputFormat == MARC_MESH_FORMAT_POV);
            m_povAxisRow->setVisible(isPov);
            const QSignalBlocker bPov(m_povAxisCombo);
            m_povAxisCombo->setCurrentIndex(
                part->povAxisMode == MARC_POV_AXIS_LH_YUP_TO_RH_ZUP ? 1 : 0);
        }
        updateImportOptionsApplyState();
        const double maxR = std::max(100.0, m_scene->plateRadius() * 2.0);
        const double maxH = std::max(50.0, m_scene->maxBuildHeight());
        m_position[0]->setRange(-maxR, maxR);
        m_position[1]->setRange(-maxR, maxR);
        m_position[2]->setRange(0.0, maxH);

        const Scene::Vec3 worldCenter = part->worldBounds.center();
        const double worldMinZ = std::max(0.0, part->worldBounds.minZ);
        const Scene::Vec3 angles = Scene::TransformMath::toExtrinsicXYZDeg(part->transform.rotationQuat);

        {
            const QSignalBlocker bx(m_position[0]);
            const QSignalBlocker by(m_position[1]);
            const QSignalBlocker bz(m_position[2]);
            m_position[0]->setValue(worldCenter[0]);
            m_position[1]->setValue(worldCenter[1]);
            m_position[2]->setValue(worldMinZ);
        }
        for (int axis = 0; axis < 3; ++axis) {
            const QSignalBlocker br(m_rotation[axis]);
            m_rotation[axis]->setValue(angles[axis]);
        }

        const Scene::Vec3 size = part->worldBounds.size();
        const QString status = part->validation.hasWarning()
                                   ? m_scene->validationSummaryText()
                                   : tr("OK (Inside Build Volume)");

        QString supStatus = tr("None");
        switch (part->support.state) {
        case Scene::PartSupportState::Generating:
            supStatus = tr("Generating...");
            break;
        case Scene::PartSupportState::Fresh:
            supStatus = tr("Aligned (%1 tris%2)")
                            .arg(part->support.triangleCount)
                            .arg(part->support.visible ? "" : ", hidden");
            break;
        case Scene::PartSupportState::Stale:
            supStatus = tr("Stale (part moved — regenerate)");
            break;
        case Scene::PartSupportState::Error:
            supStatus = tr("Error (%1)").arg(part->support.lastError);
            break;
        case Scene::PartSupportState::None:
            break;
        }

        const QString cfgStatus = part->hasCustomConfig()
                                      ? tr("Custom (%1 overrides -> %2)")
                                            .arg(part->customOverrideCount())
                                            .arg(QFileInfo(part->attachedConfigFilePath).fileName())
                                      : tr("Global Baseline");

        m_metrics->setText(tr("World AABB: %1 x %2 x %3 mm\n"
                              "Z Span: [%4, %5] mm\n"
                              "Triangles: %6 | Vol: %7 cm^3\n"
                              "Config: %8\n"
                              "Supports: %9\n"
                              "Validation: %10")
                               .arg(size[0], 0, 'f', 2)
                               .arg(size[1], 0, 'f', 2)
                               .arg(size[2], 0, 'f', 2)
                               .arg(part->worldBounds.minZ, 0, 'f', 2)
                               .arg(part->worldBounds.maxZ, 0, 'f', 2)
                               .arg(part->triangleCount)
                               .arg(part->volumeMm3 / 1000.0, 0, 'f', 3)
                               .arg(cfgStatus)
                               .arg(supStatus)
                               .arg(status));
    } else {
        if (m_sourceFormatLabel) m_sourceFormatLabel->setText(tr("—"));
        if (m_povAxisRow) m_povAxisRow->setVisible(false);
        if (m_applyImportOptsBtn) m_applyImportOptsBtn->setEnabled(false);
        m_metrics->clear();
    }
    m_refreshing = false;
}

void TransformInspectorWidget::setV22FormatOptionsEnabled(bool enabled) {
    m_v22OptionsEnabled = enabled;
    refresh();
}

double TransformInspectorWidget::selectedUnitScaleValue() const {
    if (!m_unitPresetCombo) return 0.0;
    const double preset = m_unitPresetCombo->currentData().toDouble();
    if (preset < 0.0) {
        return m_unitCustomSpin ? m_unitCustomSpin->value() : 1.0;
    }
    return preset;
}

int TransformInspectorWidget::selectedPovAxisValue() const {
    if (!m_povAxisCombo) return static_cast<int>(MARC_POV_AXIS_PRESERVE_XYZ);
    return m_povAxisCombo->currentData().toInt();
}

void TransformInspectorWidget::updateImportOptionsApplyState() {
    if (!m_applyImportOptsBtn) return;
    const Scene::PartId id = selectedId();
    const Scene::ScenePart* part = m_scene ? m_scene->part(id) : nullptr;
    if (!part || !m_v22OptionsEnabled) {
        m_applyImportOptsBtn->setEnabled(false);
        return;
    }
    const double nextScale = selectedUnitScaleValue();
    const int nextAxis = selectedPovAxisValue();
    const bool scaleChanged = std::abs(nextScale - part->unitScaleOverride) > 1e-6;
    const bool axisChanged = (part->inputFormat == MARC_MESH_FORMAT_POV) &&
                             (nextAxis != static_cast<int>(part->povAxisMode));
    m_applyImportOptsBtn->setEnabled(scaleChanged || axisChanged);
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

void TransformInspectorWidget::commitWorldPosition() {
    if (m_refreshing || !m_scene) return;
    const Scene::PartId id = selectedId();
    const Scene::ScenePart* part = m_scene->part(id);
    if (!part) return;

    const Scene::PartTransform next = m_scene->computeWorldPositionTransform(
        id,
        part->transform,
        m_position[0]->value(),
        m_position[1]->value(),
        m_position[2]->value());
    applySingleTransform(next, tr("Set Build-Plate XYZ"), true);
}

void TransformInspectorWidget::commitRotation() {
    if (m_refreshing || !m_scene) return;
    const Scene::PartId id = selectedId();
    const Scene::ScenePart* part = m_scene->part(id);
    if (!part) return;

    const Scene::Vec3 prevCenter = part->worldBounds.center();
    const double preservedZ = std::max(0.0, part->worldBounds.minZ);

    Scene::PartTransform next = part->transform;
    next.rotationQuat = Scene::TransformMath::fromExtrinsicXYZDeg(
        m_rotation[0]->value(), m_rotation[1]->value(), m_rotation[2]->value());
    next = m_scene->computeWorldPositionTransform(id, next, prevCenter[0], prevCenter[1], preservedZ);
    applySingleTransform(next, tr("Set Rotation"), true);
}

void TransformInspectorWidget::applyQuickRotation(int axis, double degrees) {
    if (!m_scene) return;
    const Scene::PartId id = selectedId();
    const Scene::ScenePart* part = m_scene->part(id);
    if (!part) return;

    const Scene::Vec3 prevCenter = part->worldBounds.center();
    const double preservedZ = std::max(0.0, part->worldBounds.minZ);

    const Scene::Vec3 unitAxis = axis == 0 ? Scene::Vec3{1.0, 0.0, 0.0}
                              : axis == 1 ? Scene::Vec3{0.0, 1.0, 0.0}
                                          : Scene::Vec3{0.0, 0.0, 1.0};
    Scene::PartTransform next = part->transform;
    const Scene::Quat delta = Scene::TransformMath::fromAxisAngle(
        unitAxis, Scene::TransformMath::degToRad(degrees));
    next.rotationQuat = Scene::TransformMath::multiplyQuat(delta, next.rotationQuat);
    next = m_scene->computeWorldPositionTransform(id, next, prevCenter[0], prevCenter[1], preservedZ);
    applySingleTransform(next, tr("Rotate %1 deg").arg(degrees, 0, 'f', 0));
}

void TransformInspectorWidget::seatSelectedOnPlate() {
    if (!m_scene) return;
    const Scene::PartId id = selectedId();
    const Scene::ScenePart* part = m_scene->part(id);
    if (!part) return;
    Scene::PartTransform next = part->transform;
    next.zLift = 0.0;
    applySingleTransform(m_scene->computeDroppedToPlateTransform(id, next),
                         tr("Seat on Build Plate (Z=0)"));
}

void TransformInspectorWidget::centerSelectedOnPlate() {
    if (!m_scene) return;
    const Scene::PartId id = selectedId();
    const Scene::ScenePart* part = m_scene->part(id);
    if (!part) return;
    applySingleTransform(m_scene->computeCenteredOnPlateTransform(id, part->transform),
                         tr("Center on Build Plate"));
}

void TransformInspectorWidget::resetSelectedOrientation() {
    if (!m_scene) return;
    const Scene::PartId id = selectedId();
    const Scene::ScenePart* part = m_scene->part(id);
    if (!part) return;
    Scene::PartTransform next = part->transform;
    next.rotationQuat = Scene::TransformMath::identityQuat();
    next.zLift = std::max(0.0, part->worldBounds.minZ);
    applySingleTransform(m_scene->computeDroppedToPlateTransform(id, next),
                         tr("Reset Orientation"));
}

} // namespace Presentation
} // namespace MarcSLM
