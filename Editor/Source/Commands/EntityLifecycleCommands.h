#pragma once
#include "Command.h"
#include "Scene/Scene.h"
#include "Scene/EntityUUID.h"
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace rv {

struct EntitySnapshotRecord
{
    json entityData;
    EntityUUID parentUUID = 0;
    EntityUUID uuid = 0;
};

class CreateEntityCommand : public Command
{
public:
    CreateEntityCommand(Scene* scene, entt::entity existingEntity);

    void SetScene(Scene* scene) override;
    void Execute() override;
    void Undo() override;
    std::string GetName() const override;

private:
    void CollectSubtree(entt::entity entity);

    Scene* m_Scene = nullptr;
    std::vector<EntitySnapshotRecord> m_Records;
    bool m_FirstExecute = false;
};

class DeleteEntityCommand : public Command
{
public:
    DeleteEntityCommand(Scene* scene, const std::vector<entt::entity>& entitiesToDelete);

    void SetScene(Scene* scene) override;
    void Execute() override;
    void Undo() override;
    std::string GetName() const override;

private:
    bool IsDescendantOf(entt::entity child, entt::entity parent) const;
    void CollectSubtree(entt::entity entity);

    Scene* m_Scene = nullptr;
    std::vector<EntitySnapshotRecord> m_Records;
};

class DuplicateEntityCommand : public Command
{
public:
    DuplicateEntityCommand(Scene* scene, const std::vector<entt::entity>& duplicatedEntities);

    void SetScene(Scene* scene) override;
    void Execute() override;
    void Undo() override;
    std::string GetName() const override;

private:
    void CollectSubtree(entt::entity entity);

    Scene* m_Scene = nullptr;
    std::vector<EntitySnapshotRecord> m_Records;
    bool m_FirstExecute = false;
};

class RenameEntityCommand : public Command
{
public:
    RenameEntityCommand(Scene* scene, entt::entity entity, const std::string& oldName, const std::string& newName);

    void SetScene(Scene* scene) override;
    void Execute() override;
    void Undo() override;
    std::string GetName() const override;

private:
    void ApplyName(const std::string& name);

    Scene* m_Scene = nullptr;
    entt::entity m_Entity = entt::null;
    EntityUUID m_UUID = 0;
    std::string m_OldName;
    std::string m_NewName;
    bool m_FirstExecute = false;
};

}
