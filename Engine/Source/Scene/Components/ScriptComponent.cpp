#include "rvelapch.h"
#include "ScriptComponent.h"

using namespace rv;

json ScriptComponent::Serialize() const
{
    json j;
    j["scriptAssetUUID"] = scriptAssetUUID.ToString();
    j["propertyValues"] = propertyValues;

    json connectionsJson = json::array();
    for (const auto& conn : signalConnections)
    {
        json entry;
        entry["sourceEntityUUID"] = std::to_string(conn.sourceEntityUUID);
        entry["signalName"] = conn.signalName;
        entry["methodName"] = conn.methodName;
        connectionsJson.push_back(std::move(entry));
    }
    j["signalConnections"] = std::move(connectionsJson);
    return j;
}
void ScriptComponent::Deserialize(const json& j)
{
    if (j.contains("scriptAssetUUID") && j["scriptAssetUUID"].is_string())
        scriptAssetUUID = AssetUUID::FromString(j.at("scriptAssetUUID").get<std::string>());
    if (j.contains("propertyValues") && j["propertyValues"].is_object())
        propertyValues = j["propertyValues"];
    else
        propertyValues = json::object();

    signalConnections.clear();
    if (j.contains("signalConnections") && j["signalConnections"].is_array())
    {
        for (const auto& entry : j["signalConnections"])
        {
            if (!entry.is_object())
                continue;

            ScriptSignalConnection conn;
            if (entry.contains("sourceEntityUUID"))
            {
                const auto& uuidVal = entry["sourceEntityUUID"];
                if (uuidVal.is_string())
                {
                    const std::string& strVal = uuidVal.get<std::string>();
                    if (!strVal.empty())
                    {
                        try { conn.sourceEntityUUID = std::stoull(strVal); }
                        catch (const std::exception&) { conn.sourceEntityUUID = 0; }
                    }
                }
                else if (uuidVal.is_number_unsigned())
                {
                    conn.sourceEntityUUID = uuidVal.get<EntityUUID>();
                }
            }
            if (entry.contains("signalName") && entry["signalName"].is_string())
                conn.signalName = entry["signalName"].get<std::string>();
            if (entry.contains("methodName") && entry["methodName"].is_string())
                conn.methodName = entry["methodName"].get<std::string>();

            signalConnections.push_back(std::move(conn));
        }
    }
}
