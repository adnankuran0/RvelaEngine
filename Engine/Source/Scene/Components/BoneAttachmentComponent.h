#pragma once
#include <nlohmann/json.hpp>
#include <string>
#include <cstdint>

namespace rv {

using json = nlohmann::json;

struct BoneAttachmentComponent
{
    bool enabled = true;
    uint64_t targetEntityUUID = 0;
    std::string boneName;
    bool inheritScale = true;

    json Serialize() const;
    void Deserialize(const json& j);
};

}
