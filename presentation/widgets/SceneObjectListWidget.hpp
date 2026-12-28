#ifndef MARCSLM_PRESENTATION_WIDGETS_SCENEOBJECTLISTWIDGET_HPP
#define MARCSLM_PRESENTATION_WIDGETS_SCENEOBJECTLISTWIDGET_HPP

#include "../../infrastructure/scene/BuildPlateScene.hpp"

#include <QWidget>

class QTreeWidget;
class QUndoStack;

namespace MarcSLM {
namespace Presentation {

class SceneObjectListWidget : public QWidget {
    Q_OBJECT

public:
    explicit SceneObjectListWidget(Scene::BuildPlateScene* scene,
                                   QUndoStack* undoStack,
                                   QWidget* parent = nullptr);

    void addFiles();
    void setOpenDialogFilter(const QString& filter);
    void setExportLoadedEnabled(bool enabled);
    void duplicateSelection();
    void deleteSelection();
    void resetSelection();
    void autoArrange();

signals:
    void focusPartRequested(int partId);
    void logMessage(const QString& message);
    void importFilesRequested(const QStringList& paths);
    void generateSupportsForPartRequested(int partId);
    void loadSupportStlForPartRequested(int partId, const QString& stlPath);
    void editPartParametersRequested(const QList<int>& partIds);
    void exportPartRequested(int partId, int targetMeshFormat);

private:
    void scheduleRebuild();
    void rebuild();
    void syncSelection();
    QList<Scene::PartId> selectedIds() const;

    Scene::BuildPlateScene* m_scene = nullptr;
    QUndoStack* m_undoStack = nullptr;
    QTreeWidget* m_tree = nullptr;
    Config::BuildConfigOverrides m_copiedOverrides{};
    QString m_openDialogFilter;
    bool m_exportLoadedEnabled = false;
    bool m_hasCopiedOverrides = false;
    bool m_syncing = false;
    bool m_rebuildScheduled = false;
};

} // namespace Presentation
} // namespace MarcSLM

#endif // MARCSLM_PRESENTATION_WIDGETS_SCENEOBJECTLISTWIDGET_HPP
