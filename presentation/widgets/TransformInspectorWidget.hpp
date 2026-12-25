#ifndef MARCSLM_PRESENTATION_WIDGETS_TRANSFORMINSPECTORWIDGET_HPP
#define MARCSLM_PRESENTATION_WIDGETS_TRANSFORMINSPECTORWIDGET_HPP

#include "../../infrastructure/scene/BuildPlateScene.hpp"

#include <QWidget>

#include <array>

class QDoubleSpinBox;
class QLabel;
class QUndoStack;

namespace MarcSLM {
namespace Presentation {

class TransformInspectorWidget : public QWidget {
    Q_OBJECT

public:
    explicit TransformInspectorWidget(Scene::BuildPlateScene* scene,
                                     QUndoStack* undoStack,
                                     QWidget* parent = nullptr);

private:
    void refresh();
    void commitPosition(int axis);
    void commitRotation();
    void commitZLift();
    void applySingleTransform(const Scene::PartTransform& transform,
                              const QString& text,
                              bool mergeable = false);
    void applyQuickRotation(int axis, double degrees);
    Scene::PartId selectedId() const;

    Scene::BuildPlateScene* m_scene = nullptr;
    QUndoStack* m_undoStack = nullptr;
    std::array<QDoubleSpinBox*, 3> m_position{};
    std::array<QDoubleSpinBox*, 3> m_rotation{};
    QDoubleSpinBox* m_zLift = nullptr;
    QLabel* m_metrics = nullptr;
    QLabel* m_selectionHint = nullptr;
    bool m_refreshing = false;
};

} // namespace Presentation
} // namespace MarcSLM

#endif // MARCSLM_PRESENTATION_WIDGETS_TRANSFORMINSPECTORWIDGET_HPP
