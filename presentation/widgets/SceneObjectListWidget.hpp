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

signals:
    void focusPartRequested(int partId);
    void logMessage(const QString& message);
    void importFilesRequested(const QStringList& paths);
    void generateSupportsForPartRequested(int partId);
    void loadSupportStlForPartRequested(int partId, const QString& stlPath);

private:
    void scheduleRebuild();
    void rebuild();
    void syncSelection();
    void addFiles();
    void duplicateSelection();
    void deleteSelection();
    void resetSelection();
    void autoArrange();
    QList<Scene::PartId> selectedIds() const;

    Scene::BuildPlateScene* m_scene = nullptr;
    QUndoStack* m_undoStack = nullptr;
    QTreeWidget* m_tree = nullptr;
    bool m_syncing = false;
    bool m_rebuildScheduled = false;
};

} // namespace Presentation
} // namespace MarcSLM

#endif // MARCSLM_PRESENTATION_WIDGETS_SCENEOBJECTLISTWIDGET_HPP
