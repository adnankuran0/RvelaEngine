#include "rvelapch.h"
#include "Scene/Components/BoneAttachmentComponent.h"

namespace rv {

json BoneAttachmentComponent::Serialize() const
{
    json j;
    j["enabled"] = enabled;
    j["targetEntityUUID"] = targetEntityUUID;
    j["boneName"] = boneName;
    j["inheritScale"] = inheritScale;
    return j;
}

void BoneAttachmentComponent::Deserialize(const json& j)
{
    enabled = j.value("enabled", true);
    targetEntityUUID = j.value("targetEntityUUID", uint64_t(0));
    boneName = j.value("boneName", std::string());
    inheritScale = j.value("inheritScale", true);
}

}
