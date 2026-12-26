#ifndef MARCSLM_PRESENTATION_COMMANDS_SCENECOMMANDS_HPP
#define MARCSLM_PRESENTATION_COMMANDS_SCENECOMMANDS_HPP

#include "../../infrastructure/scene/BuildPlateScene.hpp"

#include <QUndoCommand>

#include <utility>
#include <vector>

namespace MarcSLM {
namespace Presentation {

class AddPartsCommand final : public QUndoCommand {
public:
    AddPartsCommand(Scene::BuildPlateScene* scene,
                    std::vector<Scene::PartSnapshot> snapshots,
                    QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    Scene::BuildPlateScene* m_scene;
    std::vector<Scene::PartSnapshot> m_snapshots;
};

class RemovePartsCommand final : public QUndoCommand {
public:
    RemovePartsCommand(Scene::BuildPlateScene* scene,
                       const QList<Scene::PartId>& ids,
                       QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    Scene::BuildPlateScene* m_scene;
    std::vector<Scene::PartSnapshot> m_snapshots;
    QList<Scene::PartId> m_previousSelection;
};

class TransformPartsCommand final : public QUndoCommand {
public:
    TransformPartsCommand(
        Scene::BuildPlateScene* scene,
        std::vector<std::pair<Scene::PartId, Scene::PartTransform>> before,
        std::vector<std::pair<Scene::PartId, Scene::PartTransform>> after,
        const QString& text,
        bool alreadyApplied = false,
        bool mergeable = false,
        QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;
    int id() const override;
    bool mergeWith(const QUndoCommand* command) override;

private:
    void apply(const std::vector<std::pair<Scene::PartId, Scene::PartTransform>>& values);

    Scene::BuildPlateScene* m_scene;
    std::vector<std::pair<Scene::PartId, Scene::PartTransform>> m_before;
    std::vector<std::pair<Scene::PartId, Scene::PartTransform>> m_after;
    bool m_skipFirstRedo;
    bool m_mergeable;
};

class VisibilityCommand final : public QUndoCommand {
public:
    VisibilityCommand(Scene::BuildPlateScene* scene,
                      Scene::PartId id,
                      bool before,
                      bool after,
                      QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    Scene::BuildPlateScene* m_scene;
    Scene::PartId m_id;
    bool m_before;
    bool m_after;
};

class SetPartConfigsCommand final : public QUndoCommand {
public:
    SetPartConfigsCommand(
        Scene::BuildPlateScene* scene,
        std::vector<std::pair<Scene::PartId, Config::BuildConfigOverrides>> before,
        std::vector<std::pair<Scene::PartId, Config::BuildConfigOverrides>> after,
        const QString& text,
        QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    void apply(const std::vector<std::pair<Scene::PartId, Config::BuildConfigOverrides>>& states);

    Scene::BuildPlateScene* m_scene;
    std::vector<std::pair<Scene::PartId, Config::BuildConfigOverrides>> m_before;
    std::vector<std::pair<Scene::PartId, Config::BuildConfigOverrides>> m_after;
};

} // namespace Presentation
} // namespace MarcSLM

#endif // MARCSLM_PRESENTATION_COMMANDS_SCENECOMMANDS_HPP
