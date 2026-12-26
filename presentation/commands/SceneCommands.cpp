#include "SceneCommands.hpp"

#include <algorithm>

namespace MarcSLM {
namespace Presentation {

AddPartsCommand::AddPartsCommand(Scene::BuildPlateScene* scene,
                                 std::vector<Scene::PartSnapshot> snapshots,
                                 QUndoCommand* parent)
    : QUndoCommand(parent)
    , m_scene(scene)
    , m_snapshots(std::move(snapshots))
{
    setText(m_snapshots.size() == 1 ? QObject::tr("Add Part")
                                    : QObject::tr("Add %1 Parts").arg(m_snapshots.size()));
}

void AddPartsCommand::undo() {
    if (!m_scene) {
        return;
    }
    for (const auto& snapshot : m_snapshots) {
        m_scene->removePart(snapshot.id);
    }
    m_scene->clearSelection();
}

void AddPartsCommand::redo() {
    if (!m_scene) {
        return;
    }
    QList<Scene::PartId> added;
    for (auto& snapshot : m_snapshots) {
        snapshot.id = m_scene->insertPartFromSnapshot(snapshot, false);
        added.push_back(snapshot.id);
    }
    m_scene->setSelection(added);
}

RemovePartsCommand::RemovePartsCommand(Scene::BuildPlateScene* scene,
                                       const QList<Scene::PartId>& ids,
                                       QUndoCommand* parent)
    : QUndoCommand(parent)
    , m_scene(scene)
{
    setText(ids.size() == 1 ? QObject::tr("Delete Part")
                            : QObject::tr("Delete %1 Parts").arg(ids.size()));
    if (!m_scene) {
        return;
    }
    m_previousSelection = m_scene->selectedPartIds();
    for (Scene::PartId id : ids) {
        const Scene::PartSnapshot snapshot = m_scene->snapshotPart(id);
        if (snapshot.id > 0) {
            m_snapshots.push_back(snapshot);
        }
    }
}

void RemovePartsCommand::undo() {
    if (!m_scene) {
        return;
    }
    for (const auto& snapshot : m_snapshots) {
        m_scene->insertPartFromSnapshot(snapshot, false);
    }
    m_scene->setSelection(m_previousSelection);
}

void RemovePartsCommand::redo() {
    if (!m_scene) {
        return;
    }
    for (const auto& snapshot : m_snapshots) {
        m_scene->removePart(snapshot.id);
    }
}

TransformPartsCommand::TransformPartsCommand(
    Scene::BuildPlateScene* scene,
    std::vector<std::pair<Scene::PartId, Scene::PartTransform>> before,
    std::vector<std::pair<Scene::PartId, Scene::PartTransform>> after,
    const QString& text,
    bool alreadyApplied,
    bool mergeable,
    QUndoCommand* parent)
    : QUndoCommand(parent)
    , m_scene(scene)
    , m_before(std::move(before))
    , m_after(std::move(after))
    , m_skipFirstRedo(alreadyApplied)
    , m_mergeable(mergeable)
{
    setText(text);
}

void TransformPartsCommand::apply(
    const std::vector<std::pair<Scene::PartId, Scene::PartTransform>>& values) {
    if (m_scene) {
        m_scene->setPartsTransforms(values);
    }
}

void TransformPartsCommand::undo() {
    apply(m_before);
}

void TransformPartsCommand::redo() {
    if (m_skipFirstRedo) {
        m_skipFirstRedo = false;
        return;
    }
    apply(m_after);
}

int TransformPartsCommand::id() const {
    return m_mergeable ? 0x53434E : -1;
}

bool TransformPartsCommand::mergeWith(const QUndoCommand* command) {
    const auto* other = dynamic_cast<const TransformPartsCommand*>(command);
    if (!m_mergeable || !other || !other->m_mergeable ||
        m_scene != other->m_scene || text() != other->text() ||
        m_before.size() != other->m_before.size()) {
        return false;
    }
    for (std::size_t i = 0; i < m_before.size(); ++i) {
        if (m_before[i].first != other->m_before[i].first) {
            return false;
        }
    }
    m_after = other->m_after;
    return true;
}

VisibilityCommand::VisibilityCommand(Scene::BuildPlateScene* scene,
                                     Scene::PartId id,
                                     bool before,
                                     bool after,
                                     QUndoCommand* parent)
    : QUndoCommand(QObject::tr("Change Visibility"), parent)
    , m_scene(scene)
    , m_id(id)
    , m_before(before)
    , m_after(after)
{
}

void VisibilityCommand::undo() {
    if (m_scene) {
        m_scene->setPartVisible(m_id, m_before);
    }
}

void VisibilityCommand::redo() {
    if (m_scene) {
        m_scene->setPartVisible(m_id, m_after);
    }
}

SetPartConfigsCommand::SetPartConfigsCommand(
    Scene::BuildPlateScene* scene,
    std::vector<std::pair<Scene::PartId, Config::BuildConfigOverrides>> before,
    std::vector<std::pair<Scene::PartId, Config::BuildConfigOverrides>> after,
    const QString& text,
    QUndoCommand* parent)
    : QUndoCommand(text, parent)
    , m_scene(scene)
    , m_before(std::move(before))
    , m_after(std::move(after))
{
}

void SetPartConfigsCommand::apply(
    const std::vector<std::pair<Scene::PartId, Config::BuildConfigOverrides>>& states) {
    if (!m_scene) {
        return;
    }
    for (const auto& entry : states) {
        m_scene->setPartConfigOverrides(entry.first, entry.second);
    }
}

void SetPartConfigsCommand::undo() {
    apply(m_before);
}

void SetPartConfigsCommand::redo() {
    apply(m_after);
}

} // namespace Presentation
} // namespace MarcSLM
