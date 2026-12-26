#ifndef MARCSLM_PRESENTATION_WIDGETS_PARTCONFIGDIALOG_HPP
#define MARCSLM_PRESENTATION_WIDGETS_PARTCONFIGDIALOG_HPP

#include "ConfigParameterFormWidget.hpp"
#include "../../infrastructure/scene/BuildPlateScene.hpp"

#include <QDialog>
#include <QList>
#include <QString>

class QComboBox;
class QLabel;
class QPushButton;
class QUndoStack;

namespace MarcSLM {
namespace Presentation {

/**
 * @brief Commercial-DMLS Per-Part Parameter Assignment Dialog.
 *
 * Allows engineers to customize PerPartOverridable process, scan-strategy, and
 * support parameters on one or multiple selected parts while keeping GlobalLocked
 * parameters (Layer Thickness, gas flow angle, etc.) locked to the build plate.
 * Writes dedicated `<stlDir>/<partName>_part<id>_config.json` JSONC files on Apply.
 */
class PartConfigDialog : public QDialog {
    Q_OBJECT

public:
    explicit PartConfigDialog(Scene::BuildPlateScene* scene,
                              QUndoStack* undoStack,
                              QWidget* parent = nullptr);
    ~PartConfigDialog() override = default;

    void openForParts(const QList<Scene::PartId>& partIds);

private:
    void refreshHeaderAndValidation();
    void populateCopyFromPartCombo();
    void onCopyFromPartClicked();
    void onLoadPresetClicked();
    void onSavePresetClicked();
    void onResetToGlobalClicked();
    void onApplyClicked();

    Scene::BuildPlateScene* m_scene = nullptr;
    QUndoStack* m_undoStack = nullptr;
    QList<Scene::PartId> m_targetPartIds;

    QLabel* m_targetSummaryLabel = nullptr;
    QLabel* m_lockedLayerBannerLabel = nullptr;
    QComboBox* m_copyFromCombo = nullptr;
    ConfigParameterFormWidget* m_form = nullptr;
    QLabel* m_statusBannerLabel = nullptr;
    QPushButton* m_applyButton = nullptr;
};

} // namespace Presentation
} // namespace MarcSLM

#endif // MARCSLM_PRESENTATION_WIDGETS_PARTCONFIGDIALOG_HPP
