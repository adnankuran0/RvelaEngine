#pragma once
#include "Asset/Asset.h"
#include "Animation/AnimationTree.h"
#include <filesystem>
#include <fstream>

namespace rv {

class AnimationTreeAsset : public Asset
{
public:
    explicit AnimationTreeAsset(AssetUUID uuid) : Asset(uuid) {}

    Animation::AnimationTree& GetTree() { return m_Tree; }
    const Animation::AnimationTree& GetTree() const { return m_Tree; }

    bool SaveToFile(const std::filesystem::path& path) const
    {
        std::ofstream out(path);
        if (!out.is_open())
            return false;
        out << m_Tree.Serialize().dump(4);
        return true;
    }

    bool LoadFromJson(const nlohmann::json& j)
    {
        m_Tree.Deserialize(j);
        return true;
    }

private:
    Animation::AnimationTree m_Tree;
};

} // namespace rv
