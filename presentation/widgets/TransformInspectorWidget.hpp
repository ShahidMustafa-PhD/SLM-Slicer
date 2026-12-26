#ifndef MARCSLM_PRESENTATION_WIDGETS_TRANSFORMINSPECTORWIDGET_HPP
#define MARCSLM_PRESENTATION_WIDGETS_TRANSFORMINSPECTORWIDGET_HPP

#include "../../infrastructure/scene/BuildPlateScene.hpp"

#include <QWidget>

#include <array>

class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QUndoStack;

namespace MarcSLM {
namespace Presentation {

/**
 * @brief Displays and edits authoritative build-plate world coordinates:
 *        - X, Y: Post-rotation world AABB center on build plate (plate center = 0, 0)
 *        - Z (Support Lift): Post-rotation world minimum Z above build plate (Z >= 0)
 *        - Rx, Ry, Rz: Extrinsic XYZ Euler orientation in degrees (preserving Z elevation)
 */
class TransformInspectorWidget : public QWidget {
    Q_OBJECT

public:
    explicit TransformInspectorWidget(Scene::BuildPlateScene* scene,
                                      QUndoStack* undoStack,
                                      QWidget* parent = nullptr);

    void seatSelectedOnPlate();
    void centerSelectedOnPlate();
    void resetSelectedOrientation();

signals:
    void editPartParametersRequested(const QList<int>& partIds);

private:
    void refresh();
    void commitWorldPosition();
    void commitRotation();
    void applySingleTransform(const Scene::PartTransform& transform,
                              const QString& text,
                              bool mergeable = false);
    void applyQuickRotation(int axis, double degrees);
    Scene::PartId selectedId() const;

    Scene::BuildPlateScene* m_scene = nullptr;
    QUndoStack* m_undoStack = nullptr;
    std::array<QDoubleSpinBox*, 3> m_position{}; // [0]=WorldCenterX, [1]=WorldCenterY, [2]=WorldMinZ (zLift)
    std::array<QDoubleSpinBox*, 3> m_rotation{}; // Extrinsic XYZ degrees
    QPushButton* m_partParamsBtn = nullptr;
    QLabel* m_metrics = nullptr;
    QLabel* m_selectionHint = nullptr;
    bool m_refreshing = false;
};

} // namespace Presentation
} // namespace MarcSLM

#endif // MARCSLM_PRESENTATION_WIDGETS_TRANSFORMINSPECTORWIDGET_HPP
