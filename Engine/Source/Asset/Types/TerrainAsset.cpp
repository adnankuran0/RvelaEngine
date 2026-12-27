#include "rvelapch.h"
#include "TerrainAsset.h"
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace rv {

using json = nlohmann::json;

glm::mat4 TerrainAsset::GetTreeLocalMatrix(const TerrainTreePrototype& proto, const TerrainTreeInstance& inst) const
{
    const glm::vec2 uv = glm::clamp(inst.normalizedXZ, glm::vec2(0), glm::vec2(1));
    const auto xz = UVToLocalXZ(uv.x, uv.y);
    const float y = SampleNormalizedHeight(uv.x, uv.y) * GetMaxHeight() + inst.verticalOffset + proto.yOffset;
    glm::mat4 model(GetTreeRotation(proto, inst));
    model[3] = glm::vec4(xz.x, y, xz.y, 1.0f);
    return glm::scale(model, inst.Scale(proto) * glm::vec3(1.0f, proto.yScale, 1.0f));
}

glm::mat3 TerrainAsset::GetTreeRotation(const TerrainTreePrototype& proto, const TerrainTreeInstance& inst) const
{
    glm::mat4 localInstMat(1.0f);
    if (proto.alignToNormal)
    {
        const auto xz = UVToLocalXZ(inst.normalizedXZ.x, inst.normalizedXZ.y);
        glm::vec3 up = GetLocalNormalAt(xz.x, xz.y);
        glm::vec3 refAxis = std::abs(up.z) < 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
        glm::vec3 right = glm::normalize(glm::cross(up, refAxis));
        glm::vec3 fwd = glm::cross(right, up);
        glm::mat4 alignM(1.0f);
        alignM[0] = glm::vec4(right, 0.0f);
        alignM[1] = glm::vec4(up, 0.0f);
        alignM[2] = glm::vec4(fwd, 0.0f);
        localInstMat = localInstMat * alignM;
    }
    if (proto.fullRotation)
    {
        if (proto.rotationRandomness <= 0.0f)
            return glm::mat3(localInstMat);
        constexpr float tau = 6.28318530718f;
        const float u = inst.orientationSample.x;
        const float a = tau * inst.orientationSample.y;
        const float b = tau * inst.yawSample;
        const float r = std::sqrt(1.0f - u), t = std::sqrt(u);
        const glm::quat target(t * std::cos(b), r * std::sin(a), r * std::cos(a), t * std::sin(b));
        const auto rotation = proto.rotationRandomness >= 1.0f
            ? target : glm::slerp(glm::quat(1, 0, 0, 0), target, proto.rotationRandomness);
        return glm::mat3(localInstMat) * glm::mat3_cast(glm::normalize(rotation));
    }
    localInstMat = glm::rotate(localInstMat, inst.Yaw(proto), glm::vec3(0.0f, 1.0f, 0.0f));
    if (proto.tiltRandomness > 0.001f)
    {
        const float rx = 2.0f * inst.orientationSample.x - 1.0f;
        const float rz = 2.0f * inst.orientationSample.y - 1.0f;
        const float maxTiltRad = glm::radians(20.0f) * std::clamp(proto.tiltRandomness, 0.0f, 1.0f);
        localInstMat = glm::rotate(localInstMat, rx * maxTiltRad, glm::vec3(1.0f, 0.0f, 0.0f));
        localInstMat = glm::rotate(localInstMat, rz * maxTiltRad, glm::vec3(0.0f, 0.0f, 1.0f));
    }
    return glm::mat3(localInstMat);
}

json TerrainLayer::Serialize() const
{
    json j;
    j["name"] = name;
    j["enabled"] = enabled;
    if (albedoTextureUUID.IsValid()) j["albedoTexture"] = albedoTextureUUID.ToString();
    if (normalTextureUUID.IsValid()) j["normalTexture"] = normalTextureUUID.ToString();
    if (armTextureUUID.IsValid()) j["armTexture"] = armTextureUUID.ToString();
    if (roughnessTextureUUID.IsValid()) j["roughnessTexture"] = roughnessTextureUUID.ToString();
    if (metallicTextureUUID.IsValid()) j["metallicTexture"] = metallicTextureUUID.ToString();
    if (heightTextureUUID.IsValid()) j["heightTexture"] = heightTextureUUID.ToString();

    j["tintColor"] = { tintColor.r, tintColor.g, tintColor.b, tintColor.a };
    j["tileSize"] = { tileSize.x, tileSize.y };
    j["tileOffset"] = { tileOffset.x, tileOffset.y };
    j["normalScale"] = normalScale;
    j["roughness"] = roughness;
    j["metallic"] = metallic;
    j["ao"] = ao;
    j["heightBlendStrength"] = heightBlendStrength;
    j["useTriplanar"] = useTriplanar;
    j["triplanarSharpness"] = triplanarSharpness;
    j["autoBySlope"] = autoBySlope;
    j["minSlopeDeg"] = minSlopeDeg;
    j["maxSlopeDeg"] = maxSlopeDeg;
    j["slopeBlendDeg"] = slopeBlendDeg;
    return j;
}

void TerrainLayer::Deserialize(const json& j)
{
    name = j.value("name", name);
    enabled = j.value("enabled", enabled);

    albedoTextureUUID = j.contains("albedoTexture") ? AssetUUID::FromString(j["albedoTexture"].get<std::string>()) : AssetUUID::Invalid();
    normalTextureUUID = j.contains("normalTexture") ? AssetUUID::FromString(j["normalTexture"].get<std::string>()) : AssetUUID::Invalid();
    armTextureUUID = j.contains("armTexture") ? AssetUUID::FromString(j["armTexture"].get<std::string>()) : AssetUUID::Invalid();
    roughnessTextureUUID = j.contains("roughnessTexture") ? AssetUUID::FromString(j["roughnessTexture"].get<std::string>()) : AssetUUID::Invalid();
    metallicTextureUUID = j.contains("metallicTexture") ? AssetUUID::FromString(j["metallicTexture"].get<std::string>()) : AssetUUID::Invalid();
    heightTextureUUID = j.contains("heightTexture") ? AssetUUID::FromString(j["heightTexture"].get<std::string>()) : AssetUUID::Invalid();

    if (j.contains("tintColor") && j["tintColor"].is_array() && j["tintColor"].size() >= 3)
    {
        const auto& c = j["tintColor"];
        tintColor = { c[0].get<float>(), c[1].get<float>(), c[2].get<float>(), c.size() > 3 ? c[3].get<float>() : 1.0f };
    }
    if (j.contains("tileSize") && j["tileSize"].is_array() && j["tileSize"].size() >= 2)
        tileSize = { std::max(0.01f, j["tileSize"][0].get<float>()), std::max(0.01f, j["tileSize"][1].get<float>()) };
    if (j.contains("tileOffset") && j["tileOffset"].is_array() && j["tileOffset"].size() >= 2)
        tileOffset = { j["tileOffset"][0].get<float>(), j["tileOffset"][1].get<float>() };

    normalScale = j.value("normalScale", normalScale);
    roughness = j.value("roughness", roughness);
    metallic = j.value("metallic", metallic);
    ao = j.value("ao", ao);
    heightBlendStrength = j.value("heightBlendStrength", heightBlendStrength);
    useTriplanar = j.value("useTriplanar", useTriplanar);
    triplanarSharpness = j.value("triplanarSharpness", triplanarSharpness);
    autoBySlope = j.value("autoBySlope", autoBySlope);
    minSlopeDeg = std::clamp(j.value("minSlopeDeg", minSlopeDeg), 0.0f, 90.0f);
    maxSlopeDeg = std::clamp(j.value("maxSlopeDeg", maxSlopeDeg), minSlopeDeg, 90.0f);
    slopeBlendDeg = std::clamp(j.value("slopeBlendDeg", slopeBlendDeg), 0.5f, 45.0f);
}

json TerrainGrassPrototype::Serialize() const
{
    json j;
    j["name"] = name;
    if (prefabUUID.IsValid()) j["prefab"] = prefabUUID.ToString();
    if (meshUUID.IsValid()) j["mesh"] = meshUUID.ToString();
    if (albedoTextureUUID.IsValid()) j["albedoTexture"] = albedoTextureUUID.ToString();
    if (materialUUID.IsValid()) j["material"] = materialUUID.ToString();
    j["baseColor"] = { baseColor.r, baseColor.g, baseColor.b, baseColor.a };
    j["tipColor"] = { tipColor.r, tipColor.g, tipColor.b, tipColor.a };
    j["dryColor"] = { dryColor.r, dryColor.g, dryColor.b, dryColor.a };
    j["albedoTintStrength"] = albedoTintStrength;
    j["translucency"] = translucency;
    j["minWidth"] = minWidth;
    j["maxWidth"] = maxWidth;
    j["minHeight"] = minHeight;
    j["maxHeight"] = maxHeight;
    j["positionJitter"] = positionJitter;
    j["rotationRandomness"] = rotationRandomness;
    j["tiltRandomness"] = tiltRandomness;
    j["colorRandomness"] = colorRandomness;
    j["densityMultiplier"] = densityMultiplier;
    j["maxDistance"] = maxDistance;
    j["fadeRange"] = fadeRange;
    j["windStrength"] = windStrength;
    j["windSpeed"] = windSpeed;
    j["enableBending"] = enableBending;
    j["alphaCutoff"] = alphaCutoff;
    j["minSlopeDeg"] = minSlopeDeg;
    j["maxSlopeDeg"] = maxSlopeDeg;
    j["alignToNormal"] = alignToNormal;
    j["castShadows"] = castShadows;
    j["yOffset"] = yOffset;
    j["groundBlend"] = groundBlend;
    j["groundBlendHeight"] = groundBlendHeight;
    j["clumpStrength"] = clumpStrength;
    j["clumpScale"] = clumpScale;
    j["hiZOcclusion"] = hiZOcclusion;
    return j;
}

void TerrainGrassPrototype::Deserialize(const json& j)
{
    name = j.value("name", name);
    prefabUUID = j.contains("prefab") ? AssetUUID::FromString(j["prefab"].get<std::string>()) : AssetUUID::Invalid();
    meshUUID = j.contains("mesh") ? AssetUUID::FromString(j["mesh"].get<std::string>()) : AssetUUID::Invalid();
    albedoTextureUUID = j.contains("albedoTexture") ? AssetUUID::FromString(j["albedoTexture"].get<std::string>()) : AssetUUID::Invalid();
    materialUUID = j.contains("material") ? AssetUUID::FromString(j["material"].get<std::string>()) : AssetUUID::Invalid();

    if (j.contains("baseColor") && j["baseColor"].is_array() && j["baseColor"].size() >= 3)
    {
        const auto& c = j["baseColor"];
        baseColor = { c[0].get<float>(), c[1].get<float>(), c[2].get<float>(), c.size() > 3 ? c[3].get<float>() : 1.0f };
    }
    if (j.contains("tipColor") && j["tipColor"].is_array() && j["tipColor"].size() >= 3)
    {
        const auto& c = j["tipColor"];
        tipColor = { c[0].get<float>(), c[1].get<float>(), c[2].get<float>(), c.size() > 3 ? c[3].get<float>() : 1.0f };
    }
    if (j.contains("dryColor") && j["dryColor"].is_array() && j["dryColor"].size() >= 3)
    {
        const auto& c = j["dryColor"];
        dryColor = { c[0].get<float>(), c[1].get<float>(), c[2].get<float>(), c.size() > 3 ? c[3].get<float>() : 1.0f };
    }
    albedoTintStrength = std::clamp(j.value("albedoTintStrength", albedoTintStrength), 0.0f, 1.0f);
    translucency = std::clamp(j.value("translucency", translucency), 0.0f, 1.5f);

    minWidth = j.value("minWidth", minWidth);
    maxWidth = j.value("maxWidth", maxWidth);
    minHeight = j.value("minHeight", minHeight);
    maxHeight = j.value("maxHeight", maxHeight);
    positionJitter = std::clamp(j.value("positionJitter", positionJitter), 0.0f, 2.0f);
    rotationRandomness = std::clamp(j.value("rotationRandomness", rotationRandomness), 0.0f, 1.0f);
    tiltRandomness = std::clamp(j.value("tiltRandomness", tiltRandomness), 0.0f, 1.0f);
    colorRandomness = std::clamp(j.value("colorRandomness", colorRandomness), 0.0f, 1.0f);
    densityMultiplier = j.value("densityMultiplier", densityMultiplier);
    maxDistance = j.value("maxDistance", maxDistance);
    fadeRange = j.value("fadeRange", fadeRange);
    windStrength = j.value("windStrength", windStrength);
    windSpeed = j.value("windSpeed", windSpeed);
    enableBending = j.value("enableBending", enableBending);
    alphaCutoff = j.value("alphaCutoff", alphaCutoff);
    minSlopeDeg = j.value("minSlopeDeg", minSlopeDeg);
    maxSlopeDeg = j.value("maxSlopeDeg", maxSlopeDeg);
    alignToNormal = j.value("alignToNormal", alignToNormal);
    castShadows = j.value("castShadows", castShadows);
    yOffset = std::clamp(j.value("yOffset", yOffset), -10.0f, 10.0f);
    groundBlend = std::clamp(j.value("groundBlend", groundBlend), 0.0f, 1.0f);
    groundBlendHeight = std::clamp(j.value("groundBlendHeight", groundBlendHeight), 0.05f, 1.0f);
    clumpStrength = std::clamp(j.value("clumpStrength", clumpStrength), 0.0f, 1.0f);
    clumpScale = std::clamp(j.value("clumpScale", clumpScale), 1.0f, 100.0f);
    hiZOcclusion = j.value("hiZOcclusion", hiZOcclusion);
}

json TerrainTreePrototype::Serialize() const
{
    json j;
    j["name"] = name;
    if (prefabUUID.IsValid()) j["prefab"] = prefabUUID.ToString();
    if (meshUUID.IsValid()) j["mesh"] = meshUUID.ToString();
    if (materialUUID.IsValid()) j["material"] = materialUUID.ToString();
    j["minScale"] = minScale;
    j["maxScale"] = maxScale;
    j["maxDistance"] = maxDistance;
    j["fullRotation"] = fullRotation;
    j["randomYaw"] = (rotationRandomness > 0.001f);
    j["rotationRandomness"] = rotationRandomness;
    j["yOffset"] = yOffset;
    j["yScale"] = yScale;
    j["groundBlend"] = groundBlend;
    j["groundBlendHeight"] = groundBlendHeight;
    j["groundBlendDistance"] = groundBlendDistance;
    j["impostorDistance"] = impostorDistance;
    j["impostorQuality"] = impostorQuality;
    j["impostorParallax"] = impostorParallax;
    j["impostorPixelDepth"] = impostorPixelDepth;
    j["groundBlendAlbedoOnly"] = groundBlendAlbedoOnly;
    j["scaleRandomness"] = scaleRandomness;
    j["tiltRandomness"] = tiltRandomness;
    j["alignToNormal"] = alignToNormal;
    j["castShadows"] = castShadows;
    j["hasCollider"] = (colliderMode != TerrainTreeColliderMode::None);
    j["colliderMode"] = static_cast<int>(colliderMode);
    j["colliderRadius"] = colliderRadius;
    j["colliderHalfHeight"] = colliderHalfHeight;
    j["colliderOffset"] = { colliderOffset.x, colliderOffset.y, colliderOffset.z };
    j["affectNavMesh"] = affectNavMesh;
    return j;
}

void TerrainTreePrototype::Deserialize(const json& j)
{
    name = j.value("name", name);
    prefabUUID = j.contains("prefab") ? AssetUUID::FromString(j["prefab"].get<std::string>()) : AssetUUID::Invalid();
    meshUUID = j.contains("mesh") ? AssetUUID::FromString(j["mesh"].get<std::string>()) : AssetUUID::Invalid();
    materialUUID = j.contains("material") ? AssetUUID::FromString(j["material"].get<std::string>()) : AssetUUID::Invalid();
    minScale = j.value("minScale", minScale);
    maxScale = j.value("maxScale", maxScale);
    maxDistance = j.value("maxDistance", maxDistance);
    fullRotation = j.value("fullRotation", false);
    randomYaw = j.value("randomYaw", randomYaw);
    if (j.contains("rotationRandomness"))
        rotationRandomness = std::clamp(j.value("rotationRandomness", rotationRandomness), 0.0f, 1.0f);
    else
        rotationRandomness = randomYaw ? 1.0f : 0.0f;
    randomYaw = (rotationRandomness > 0.001f);
    yOffset = std::clamp(j.value("yOffset", yOffset), -100.0f, 100.0f);
    yScale = std::clamp(j.value("yScale", yScale), 0.01f, 20.0f);
    groundBlend = std::clamp(j.value("groundBlend", groundBlend), 0.0f, 1.0f);
    groundBlendDistance = std::clamp(j.value("groundBlendDistance", groundBlendDistance), 1.0f, 500.0f);
    impostorDistance = std::clamp(j.value("impostorDistance", 0.0f), 0.0f, 2500.0f);
    impostorQuality = std::clamp(j.value("impostorQuality", 0), 0, 3);
    impostorParallax = j.value("impostorParallax", false);
    impostorPixelDepth = j.value("impostorPixelDepth", false);
    groundBlendAlbedoOnly = j.value("groundBlendAlbedoOnly", true);
    groundBlendHeight = std::clamp(j.value("groundBlendHeight", groundBlendHeight), 0.01f, 10.0f);
    scaleRandomness = std::clamp(j.value("scaleRandomness", scaleRandomness), 0.0f, 1.0f);
    tiltRandomness = std::clamp(j.value("tiltRandomness", tiltRandomness), 0.0f, 1.0f);
    alignToNormal = j.value("alignToNormal", alignToNormal);
    castShadows = j.value("castShadows", castShadows);
    hasCollider = j.value("hasCollider", hasCollider);
    if (j.contains("colliderMode"))
    {
        colliderMode = static_cast<TerrainTreeColliderMode>(std::clamp(j["colliderMode"].get<int>(), 0, 2));
        hasCollider = (colliderMode != TerrainTreeColliderMode::None);
    }
    else
    {
        colliderMode = hasCollider ? TerrainTreeColliderMode::Capsule : TerrainTreeColliderMode::None;
    }
    colliderRadius = j.value("colliderRadius", colliderRadius);
    colliderHalfHeight = j.value("colliderHalfHeight", colliderHalfHeight);
    if (j.contains("colliderOffset") && j["colliderOffset"].is_array() && j["colliderOffset"].size() >= 3)
    {
        const auto& o = j["colliderOffset"];
        colliderOffset = { o[0].get<float>(), o[1].get<float>(), o[2].get<float>() };
    }
    affectNavMesh = j.value("affectNavMesh", affectNavMesh);
}

TerrainAsset::TerrainAsset(AssetUUID uuid)
    : Asset(uuid)
{
    Initialize();
}

uint32_t TerrainAsset::SanitizeHeightResolution(uint32_t requested)
{
    static constexpr uint32_t validResolutions[] = { 65, 129, 257, 513, 1025, 2049, 4097 };
    uint32_t best = 513;
    uint32_t bestDiff = UINT32_MAX;
    for (uint32_t r : validResolutions)
    {
        uint32_t diff = requested > r ? (requested - r) : (r - requested);
        if (diff < bestDiff)
        {
            bestDiff = diff;
            best = r;
        }
    }
    return best;
}

uint32_t TerrainAsset::SanitizeMapResolution(uint32_t requested)
{
    static constexpr uint32_t validResolutions[] = { 64, 128, 256, 512, 1024, 2048, 4096 };
    uint32_t best = 512;
    uint32_t bestDiff = UINT32_MAX;
    for (uint32_t r : validResolutions)
    {
        uint32_t diff = requested > r ? (requested - r) : (r - requested);
        if (diff < bestDiff)
        {
            bestDiff = diff;
            best = r;
        }
    }
    return best;
}

void TerrainAsset::Initialize(uint32_t heightResolution,
                              float worldWidth,
                              float worldLength,
                              float maxHeight,
                              uint32_t splatResolution,
                              uint32_t grassResolution)
{
    m_HeightResolution = SanitizeHeightResolution(heightResolution);
    m_SplatResolution = SanitizeMapResolution(splatResolution);
    m_GrassResolution = SanitizeMapResolution(grassResolution);

    m_WorldWidth = std::max(1.0f, worldWidth);
    m_WorldLength = std::max(1.0f, worldLength);
    m_MaxHeight = std::max(0.1f, maxHeight);

    m_Heights.assign(static_cast<size_t>(m_HeightResolution) * m_HeightResolution, 0.0f);

    uint32_t quads = m_HeightResolution - 1;
    m_HoleMask.assign(static_cast<size_t>(quads) * quads, 0u);

    const size_t splatPixels = static_cast<size_t>(m_SplatResolution) * m_SplatResolution;
    m_SplatMaps[0].assign(splatPixels * 4, 0u);
    m_SplatMaps[1].assign(splatPixels * 4, 0u);
    for (size_t i = 0; i < splatPixels; ++i)
    {
        m_SplatMaps[0][i * 4 + 0] = 255u;
    }

    for (size_t i = 0; i < MAX_TERRAIN_LAYERS; ++i)
    {
        m_Layers[i] = TerrainLayer{};
        m_Layers[i].name = "Layer " + std::to_string(i);
        m_Layers[i].enabled = (i == 0);
    }

    m_GrassPrototypes.clear();
    m_GrassDensityMaps.clear();
    m_TreePrototypes.clear();
    m_TreeInstances.clear();

    MarkAllHeightsDirty();
    MarkAllHolesDirty();
    MarkAllSplatsDirty();
    ++m_LayerRevision;
    ++m_GrassRevision;
    MarkTreeSourcesDirty();
    m_AssetDirty = false;
    SetState(AssetState::LOADED);
}

void TerrainAsset::ResizeHeightmap(uint32_t newHeightResolution)
{
    uint32_t sanitized = SanitizeHeightResolution(newHeightResolution);
    if (sanitized == m_HeightResolution)
        return;

    std::vector<float> newHeights(static_cast<size_t>(sanitized) * sanitized, 0.0f);
    for (uint32_t z = 0; z < sanitized; ++z)
    {
        float v = static_cast<float>(z) / static_cast<float>(sanitized - 1);
        for (uint32_t x = 0; x < sanitized; ++x)
        {
            float u = static_cast<float>(x) / static_cast<float>(sanitized - 1);
            newHeights[static_cast<size_t>(z) * sanitized + x] = SampleNormalizedHeight(u, v);
        }
    }

    uint32_t newQuads = sanitized - 1;
    std::vector<uint8_t> newHoles(static_cast<size_t>(newQuads) * newQuads, 0u);
    for (uint32_t z = 0; z < newQuads; ++z)
    {
        float v = (static_cast<float>(z) + 0.5f) / static_cast<float>(newQuads);
        for (uint32_t x = 0; x < newQuads; ++x)
        {
            float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(newQuads);
            newHoles[static_cast<size_t>(z) * newQuads + x] = IsHoleAtUV(u, v) ? 1u : 0u;
        }
    }

    m_HeightResolution = sanitized;
    m_Heights = std::move(newHeights);
    m_HoleMask = std::move(newHoles);
    MarkAllHeightsDirty();
    MarkAllHolesDirty();
    m_AssetDirty = true;
}

static std::vector<uint8_t> ResampleImageBilinear(const std::vector<uint8_t>& src, uint32_t srcRes, uint32_t dstRes, uint32_t channels)
{
    std::vector<uint8_t> dst(static_cast<size_t>(dstRes) * dstRes * channels, 0u);
    if (src.empty() || srcRes == 0)
        return dst;

    for (uint32_t z = 0; z < dstRes; ++z)
    {
        float fz = (dstRes > 1) ? (static_cast<float>(z) / static_cast<float>(dstRes - 1)) * static_cast<float>(srcRes - 1) : 0.0f;
        uint32_t z0 = std::min(static_cast<uint32_t>(fz), srcRes - 1);
        uint32_t z1 = std::min(z0 + 1, srcRes - 1);
        float tz = fz - static_cast<float>(z0);

        for (uint32_t x = 0; x < dstRes; ++x)
        {
            float fx = (dstRes > 1) ? (static_cast<float>(x) / static_cast<float>(dstRes - 1)) * static_cast<float>(srcRes - 1) : 0.0f;
            uint32_t x0 = std::min(static_cast<uint32_t>(fx), srcRes - 1);
            uint32_t x1 = std::min(x0 + 1, srcRes - 1);
            float tx = fx - static_cast<float>(x0);

            size_t dstBase = (static_cast<size_t>(z) * dstRes + x) * channels;
            size_t s00 = (static_cast<size_t>(z0) * srcRes + x0) * channels;
            size_t s10 = (static_cast<size_t>(z0) * srcRes + x1) * channels;
            size_t s01 = (static_cast<size_t>(z1) * srcRes + x0) * channels;
            size_t s11 = (static_cast<size_t>(z1) * srcRes + x1) * channels;

            for (uint32_t c = 0; c < channels; ++c)
            {
                float top = glm::mix(static_cast<float>(src[s00 + c]), static_cast<float>(src[s10 + c]), tx);
                float bot = glm::mix(static_cast<float>(src[s01 + c]), static_cast<float>(src[s11 + c]), tx);
                float val = glm::mix(top, bot, tz);
                dst[dstBase + c] = static_cast<uint8_t>(std::clamp(std::round(val), 0.0f, 255.0f));
            }
        }
    }
    return dst;
}

void TerrainAsset::ResizeSplatmaps(uint32_t newSplatResolution)
{
    uint32_t sanitized = SanitizeMapResolution(newSplatResolution);
    if (sanitized == m_SplatResolution)
        return;

    m_SplatMaps[0] = ResampleImageBilinear(m_SplatMaps[0], m_SplatResolution, sanitized, 4);
    m_SplatMaps[1] = ResampleImageBilinear(m_SplatMaps[1], m_SplatResolution, sanitized, 4);
    m_SplatResolution = sanitized;
    MarkAllSplatsDirty();
    m_AssetDirty = true;
}

void TerrainAsset::ResizeGrassMaps(uint32_t newGrassResolution)
{
    uint32_t sanitized = SanitizeMapResolution(newGrassResolution);
    if (sanitized == m_GrassResolution)
        return;

    for (auto& map : m_GrassDensityMaps)
    {
        map = ResampleImageBilinear(map, m_GrassResolution, sanitized, 1);
    }
    m_GrassResolution = sanitized;
    ++m_GrassRevision;
    m_AssetDirty = true;
}

void TerrainAsset::SetDimensions(float worldWidth, float worldLength, float maxHeight)
{
    m_WorldWidth = std::max(1.0f, worldWidth);
    m_WorldLength = std::max(1.0f, worldLength);
    m_MaxHeight = std::max(0.1f, maxHeight);
    MarkAllHeightsDirty();
    m_AssetDirty = true;
}

AABB TerrainAsset::GetLocalAABB() const
{
    return AABB(
        glm::vec3(-0.5f * m_WorldWidth, 0.0f, -0.5f * m_WorldLength),
        glm::vec3( 0.5f * m_WorldWidth, m_MaxHeight,  0.5f * m_WorldLength)
    );
}

size_t TerrainAsset::AddGrassPrototype(const TerrainGrassPrototype& proto)
{
    if (m_GrassPrototypes.size() >= MAX_TERRAIN_GRASS_PROTOTYPES)
        return m_GrassPrototypes.size() - 1;

    m_GrassPrototypes.push_back(proto);
    m_GrassDensityMaps.emplace_back(static_cast<size_t>(m_GrassResolution) * m_GrassResolution, 0u);
    ++m_GrassRevision;
    m_AssetDirty = true;
    return m_GrassPrototypes.size() - 1;
}

void TerrainAsset::RemoveGrassPrototype(size_t index)
{
    if (index >= m_GrassPrototypes.size())
        return;

    m_GrassPrototypes.erase(m_GrassPrototypes.begin() + static_cast<ptrdiff_t>(index));
    if (index < m_GrassDensityMaps.size())
        m_GrassDensityMaps.erase(m_GrassDensityMaps.begin() + static_cast<ptrdiff_t>(index));
    ++m_GrassRevision;
    m_AssetDirty = true;
}

uint32_t TerrainAsset::TreeCellAxis(float uv)
{
    if (!(uv > 0.0f)) return 0;
    return uv >= 1.0f ? TREE_GRID_SIDE - 1 : static_cast<uint32_t>(uv * TREE_GRID_SIDE);
}

static uint32_t TreeCellIndex(const TerrainTreeInstance& tree)
{
    return TerrainAsset::TreeCellAxis(tree.normalizedXZ.y) * TREE_GRID_SIDE
         + TerrainAsset::TreeCellAxis(tree.normalizedXZ.x);
}

void TerrainAsset::IndexTree(uint32_t index)
{
    const auto& tree = m_TreeInstances[index];
    auto& cell = m_TreeCells[TreeCellIndex(tree)];
    m_TreeSlots.push_back(static_cast<uint32_t>(cell.indices.size()));
    cell.indices.push_back(index);
    if (tree.prototypeIndex < cell.counts.size())
        ++cell.counts[tree.prototypeIndex];
}

void TerrainAsset::MarkTreesDirty()
{
    MarkTreeAppearanceDirty();
    ++m_TreePhysicsRevision;
    for (auto& cell : m_TreeCells)
    {
        cell.indices.clear();
        cell.counts.fill(0);
        cell.renderRevision = m_TreeRevision;
        cell.physicsRevision = m_TreePhysicsRevision;
    }
    m_TreeSlots.clear();
    m_TreeSlots.reserve(m_TreeInstances.size());
    for (uint32_t i = 0; i < m_TreeInstances.size(); ++i)
        IndexTree(i);
}

void TerrainAsset::MarkTreeSourcesDirty()
{
    ++m_TreeSourceRevision;
    ++m_TreeShapeRevision;
    MarkTreesDirty();
}

void TerrainAsset::MarkTreeTransformDirty(size_t prototype)
{
    MarkTreeAppearanceDirty();
    for (auto& cell : m_TreeCells)
        if (prototype < cell.counts.size() && cell.counts[prototype])
            cell.renderRevision = m_TreeRevision;
}

void TerrainAsset::MarkTreePhysicsDirty(size_t prototype)
{
    ++m_TreeShapeRevision;
    m_AssetDirty = true;
    ++m_TreePhysicsRevision;
    for (auto& cell : m_TreeCells)
        if (prototype < cell.counts.size() && cell.counts[prototype])
            cell.physicsRevision = m_TreePhysicsRevision;
}

void TerrainAsset::SwapTrees(uint32_t a, uint32_t b)
{
    if (a == b) return;
    m_TreeCells[TreeCellIndex(m_TreeInstances[a])].indices[m_TreeSlots[a]] = b;
    m_TreeCells[TreeCellIndex(m_TreeInstances[b])].indices[m_TreeSlots[b]] = a;
    std::swap(m_TreeInstances[a], m_TreeInstances[b]);
    std::swap(m_TreeSlots[a], m_TreeSlots[b]);
}

void TerrainAsset::InsertTree(size_t index, const TerrainTreeInstance& instance)
{
    if (index > m_TreeInstances.size()) return;
    const bool collides = instance.prototypeIndex < m_TreePrototypes.size() && m_TreePrototypes[instance.prototypeIndex].hasCollider;
    auto& cell = m_TreeCells[TreeCellIndex(instance)];
    const auto tail = static_cast<uint32_t>(m_TreeInstances.size());
    m_TreeInstances.push_back(instance);
    IndexTree(tail);
    SwapTrees(static_cast<uint32_t>(index), tail);
    cell.renderRevision = ++m_TreeRevision;
    if (collides) cell.physicsRevision = ++m_TreePhysicsRevision;
    m_AssetDirty = true;
}

void TerrainAsset::EraseTree(size_t index)
{
    if (index >= m_TreeInstances.size()) return;
    SwapTrees(static_cast<uint32_t>(index), static_cast<uint32_t>(m_TreeInstances.size() - 1));
    const auto& tree = m_TreeInstances.back();
    const bool collides = tree.prototypeIndex < m_TreePrototypes.size() && m_TreePrototypes[tree.prototypeIndex].hasCollider;
    auto& cell = m_TreeCells[TreeCellIndex(tree)];
    const uint32_t slot = m_TreeSlots.back();
    cell.indices[slot] = cell.indices.back();
    m_TreeSlots[cell.indices[slot]] = slot;
    cell.indices.pop_back();
    if (tree.prototypeIndex < cell.counts.size())
        --cell.counts[tree.prototypeIndex];
    m_TreeSlots.pop_back();
    m_TreeInstances.pop_back();
    cell.renderRevision = ++m_TreeRevision;
    if (collides) cell.physicsRevision = ++m_TreePhysicsRevision;
    m_AssetDirty = true;
}

size_t TerrainAsset::AddTreePrototype(const TerrainTreePrototype& proto)
{
    if (m_TreePrototypes.size() >= MAX_TERRAIN_TREE_PROTOTYPES)
        return m_TreePrototypes.size() - 1;

    m_TreePrototypes.push_back(proto);
    MarkTreeSourcesDirty();
    m_AssetDirty = true;
    return m_TreePrototypes.size() - 1;
}

void TerrainAsset::RemoveTreePrototype(size_t index)
{
    if (index >= m_TreePrototypes.size())
        return;

    m_TreePrototypes.erase(m_TreePrototypes.begin() + static_cast<ptrdiff_t>(index));

    m_TreeInstances.erase(
        std::remove_if(m_TreeInstances.begin(), m_TreeInstances.end(),
            [index](const TerrainTreeInstance& inst) { return inst.prototypeIndex == index; }),
        m_TreeInstances.end()
    );

    for (auto& inst : m_TreeInstances)
    {
        if (inst.prototypeIndex > index)
            --inst.prototypeIndex;
    }

    MarkTreeSourcesDirty();
    m_AssetDirty = true;
}

float TerrainAsset::GetNormalizedHeightTexel(uint32_t x, uint32_t z) const
{
    if (m_Heights.empty() || m_HeightResolution == 0)
        return 0.0f;

    x = std::min(x, m_HeightResolution - 1);
    z = std::min(z, m_HeightResolution - 1);
    return m_Heights[static_cast<size_t>(z) * m_HeightResolution + x];
}

void TerrainAsset::SetNormalizedHeightTexel(uint32_t x, uint32_t z, float normalizedHeight)
{
    if (x >= m_HeightResolution || z >= m_HeightResolution)
        return;

    m_Heights[static_cast<size_t>(z) * m_HeightResolution + x] = std::clamp(normalizedHeight, 0.0f, 1.0f);
}

bool TerrainAsset::IsHoleCell(uint32_t cellX, uint32_t cellZ) const
{
    uint32_t quads = GetQuadCountPerSide();
    if (quads == 0 || m_HoleMask.empty())
        return false;

    cellX = std::min(cellX, quads - 1);
    cellZ = std::min(cellZ, quads - 1);
    return m_HoleMask[static_cast<size_t>(cellZ) * quads + cellX] != 0;
}

void TerrainAsset::SetHoleCell(uint32_t cellX, uint32_t cellZ, bool isHole)
{
    uint32_t quads = GetQuadCountPerSide();
    if (cellX >= quads || cellZ >= quads || m_HoleMask.empty())
        return;

    m_HoleMask[static_cast<size_t>(cellZ) * quads + cellX] = isHole ? 1u : 0u;
}

bool TerrainAsset::IsHoleAtUV(float u, float v) const
{
    uint32_t quads = GetQuadCountPerSide();
    if (quads == 0 || m_HoleMask.empty())
        return false;

    u = std::clamp(u, 0.0f, 1.0f);
    v = std::clamp(v, 0.0f, 1.0f);
    uint32_t cx = std::min(static_cast<uint32_t>(u * static_cast<float>(quads)), quads - 1);
    uint32_t cz = std::min(static_cast<uint32_t>(v * static_cast<float>(quads)), quads - 1);
    return IsHoleCell(cx, cz);
}

glm::vec2 TerrainAsset::LocalXZToUV(float localX, float localZ) const
{
    float u = (localX / m_WorldWidth) + 0.5f;
    float v = (localZ / m_WorldLength) + 0.5f;
    return glm::vec2(u, v);
}

glm::vec2 TerrainAsset::UVToLocalXZ(float u, float v) const
{
    return glm::vec2((u - 0.5f) * m_WorldWidth, (v - 0.5f) * m_WorldLength);
}

float TerrainAsset::SampleNormalizedHeight(float u, float v) const
{
    if (m_Heights.empty() || m_HeightResolution < 2)
        return 0.0f;

    u = std::clamp(u, 0.0f, 1.0f);
    v = std::clamp(v, 0.0f, 1.0f);

    float fx = u * static_cast<float>(m_HeightResolution - 1);
    float fz = v * static_cast<float>(m_HeightResolution - 1);

    uint32_t x0 = std::min(static_cast<uint32_t>(fx), m_HeightResolution - 1);
    uint32_t z0 = std::min(static_cast<uint32_t>(fz), m_HeightResolution - 1);
    uint32_t x1 = std::min(x0 + 1, m_HeightResolution - 1);
    uint32_t z1 = std::min(z0 + 1, m_HeightResolution - 1);

    float tx = fx - static_cast<float>(x0);
    float tz = fz - static_cast<float>(z0);

    float h00 = GetNormalizedHeightTexel(x0, z0);
    float h10 = GetNormalizedHeightTexel(x1, z0);
    float h01 = GetNormalizedHeightTexel(x0, z1);
    float h11 = GetNormalizedHeightTexel(x1, z1);

    float h0 = glm::mix(h00, h10, tx);
    float h1 = glm::mix(h01, h11, tx);
    return glm::mix(h0, h1, tz);
}

float TerrainAsset::GetLocalHeightAt(float localX, float localZ) const
{
    glm::vec2 uv = LocalXZToUV(localX, localZ);
    return SampleNormalizedHeight(uv.x, uv.y) * m_MaxHeight;
}

glm::vec3 TerrainAsset::GetLocalNormalAt(float localX, float localZ) const
{
    if (m_HeightResolution < 2)
        return glm::vec3(0.0f, 1.0f, 0.0f);

    float dx = m_WorldWidth / static_cast<float>(m_HeightResolution - 1);
    float dz = m_WorldLength / static_cast<float>(m_HeightResolution - 1);

    float hL = GetLocalHeightAt(localX - dx, localZ);
    float hR = GetLocalHeightAt(localX + dx, localZ);
    float hD = GetLocalHeightAt(localX, localZ - dz);
    float hU = GetLocalHeightAt(localX, localZ + dz);

    glm::vec3 n((hL - hR) / (2.0f * dx), 1.0f, (hD - hU) / (2.0f * dz));
    return glm::normalize(n);
}

int TerrainAsset::GetDominantLayerAtUV(float u, float v) const
{
    if (m_SplatResolution == 0 || m_SplatMaps[0].empty())
        return 0;

    u = std::clamp(u, 0.0f, 1.0f);
    v = std::clamp(v, 0.0f, 1.0f);

    uint32_t sx = std::min(static_cast<uint32_t>(u * static_cast<float>(m_SplatResolution - 1) + 0.5f), m_SplatResolution - 1);
    uint32_t sz = std::min(static_cast<uint32_t>(v * static_cast<float>(m_SplatResolution - 1) + 0.5f), m_SplatResolution - 1);
    size_t idx = (static_cast<size_t>(sz) * m_SplatResolution + sx) * 4;

    int bestLayer = 0;
    uint8_t bestWeight = 0;

    for (int c = 0; c < 4; ++c)
    {
        uint8_t w0 = m_SplatMaps[0][idx + c];
        if (w0 > bestWeight && m_Layers[c].enabled)
        {
            bestWeight = w0;
            bestLayer = c;
        }
    }
    if (!m_SplatMaps[1].empty())
    {
        for (int c = 0; c < 4; ++c)
        {
            uint8_t w1 = m_SplatMaps[1][idx + c];
            if (w1 > bestWeight && m_Layers[4 + c].enabled)
            {
                bestWeight = w1;
                bestLayer = 4 + c;
            }
        }
    }
    return bestLayer;
}

int TerrainAsset::GetDominantLayerAtLocal(float localX, float localZ) const
{
    glm::vec2 uv = LocalXZToUV(localX, localZ);
    return GetDominantLayerAtUV(uv.x, uv.y);
}

float TerrainAsset::SampleLayerWeightAtUV(float u, float v, int layerIndex) const
{
    if (m_SplatResolution == 0 || layerIndex < 0 || layerIndex >= static_cast<int>(MAX_TERRAIN_LAYERS))
        return 0.0f;

    const auto& map = (layerIndex < 4) ? m_SplatMaps[0] : m_SplatMaps[1];
    if (map.empty())
        return 0.0f;

    u = std::clamp(u, 0.0f, 1.0f);
    v = std::clamp(v, 0.0f, 1.0f);

    const uint32_t sx = std::min(static_cast<uint32_t>(u * static_cast<float>(m_SplatResolution - 1) + 0.5f), m_SplatResolution - 1);
    const uint32_t sz = std::min(static_cast<uint32_t>(v * static_cast<float>(m_SplatResolution - 1) + 0.5f), m_SplatResolution - 1);
    const int channel = layerIndex & 3;
    const size_t idx = (static_cast<size_t>(sz) * m_SplatResolution + sx) * 4 + static_cast<size_t>(channel);
    if (idx >= map.size())
        return 0.0f;

    return static_cast<float>(map[idx]) / 255.0f;
}

bool TerrainAsset::RaycastLocal(const glm::vec3& rayOriginLocal,
                                const glm::vec3& rayDirLocal,
                                float maxDistance,
                                float& outT,
                                glm::vec3& outHitLocal,
                                bool ignoreHoles) const
{
    if (!IsValid())
        return false;

    AABB box = GetLocalAABB();
    box.min.y -= 1.0f;
    box.max.y += 1.0f;
    glm::vec3 invDir(
        std::abs(rayDirLocal.x) > 1e-7f ? 1.0f / rayDirLocal.x : 1e7f,
        std::abs(rayDirLocal.y) > 1e-7f ? 1.0f / rayDirLocal.y : 1e7f,
        std::abs(rayDirLocal.z) > 1e-7f ? 1.0f / rayDirLocal.z : 1e7f
    );

    glm::vec3 t0s = (box.min - rayOriginLocal) * invDir;
    glm::vec3 t1s = (box.max - rayOriginLocal) * invDir;
    glm::vec3 tsmaller = glm::min(t0s, t1s);
    glm::vec3 tbigger = glm::max(t0s, t1s);

    float tEnter = std::max(0.0f, std::max(tsmaller.x, std::max(tsmaller.y, tsmaller.z)));
    float tExit = std::min(maxDistance, std::min(tbigger.x, std::min(tbigger.y, tbigger.z)));

    if (tEnter > tExit)
        return false;

    float cellSizeX = m_WorldWidth / static_cast<float>(m_HeightResolution - 1);
    float cellSizeZ = m_WorldLength / static_cast<float>(m_HeightResolution - 1);
    float baseStep = std::max(0.05f, 0.5f * std::min(cellSizeX, cellSizeZ));

    float totalSpan = tExit - tEnter;
    int maxSteps = 2048;
    float stepSize = std::max(baseStep, totalSpan / static_cast<float>(maxSteps));

    float prevT = tEnter;
    glm::vec3 prevPos = rayOriginLocal + rayDirLocal * prevT;
    float prevDiff = prevPos.y - GetLocalHeightAt(prevPos.x, prevPos.z);

    if (std::abs(prevDiff) < 1e-4f)
    {
        glm::vec2 uv = LocalXZToUV(prevPos.x, prevPos.z);
        if (ignoreHoles || !IsHoleAtUV(uv.x, uv.y))
        {
            outT = prevT;
            outHitLocal = prevPos;
            return true;
        }
    }

    for (float t = tEnter + stepSize; t <= tExit + stepSize * 0.5f; t += stepSize)
    {
        float clampedT = std::min(t, tExit);
        glm::vec3 pos = rayOriginLocal + rayDirLocal * clampedT;
        float terrainH = GetLocalHeightAt(pos.x, pos.z);
        float diff = pos.y - terrainH;

        if ((prevDiff >= 0.0f && diff <= 0.0f) || (prevDiff <= 0.0f && diff >= 0.0f))
        {
            float lo = prevT;
            float hi = clampedT;
            for (int iter = 0; iter < 10; ++iter)
            {
                float mid = 0.5f * (lo + hi);
                glm::vec3 midPos = rayOriginLocal + rayDirLocal * mid;
                float midDiff = midPos.y - GetLocalHeightAt(midPos.x, midPos.z);
                if ((prevDiff >= 0.0f && midDiff >= 0.0f) || (prevDiff < 0.0f && midDiff < 0.0f))
                    lo = mid;
                else
                    hi = mid;
            }

            float hitT = 0.5f * (lo + hi);
            glm::vec3 hitPos = rayOriginLocal + rayDirLocal * hitT;
            hitPos.y = GetLocalHeightAt(hitPos.x, hitPos.z);

            glm::vec2 hitUV = LocalXZToUV(hitPos.x, hitPos.z);
            if (ignoreHoles || !IsHoleAtUV(hitUV.x, hitUV.y))
            {
                outT = hitT;
                outHitLocal = hitPos;
                return true;
            }
        }

        prevT = clampedT;
        prevDiff = diff;
        if (clampedT >= tExit)
            break;
    }

    return false;
}

void TerrainAsset::MarkHeightsDirty(uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ)
{
    if (m_HeightResolution == 0)
        return;

    maxX = std::min(maxX, m_HeightResolution - 1);
    maxZ = std::min(maxZ, m_HeightResolution - 1);
    minX = std::min(minX, maxX);
    minZ = std::min(minZ, maxZ);

    m_RenderHeightDirtyRect.Expand(minX, minZ, maxX, maxZ);
    m_PhysicsHeightDirtyRect.Expand(minX, minZ, maxX, maxZ);
    ++m_HeightRevision;
    m_AssetDirty = true;
}

void TerrainAsset::MarkAllHeightsDirty()
{
    if (m_HeightResolution > 0)
        MarkHeightsDirty(0, 0, m_HeightResolution - 1, m_HeightResolution - 1);
}

void TerrainAsset::MarkHolesDirty(uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ)
{
    uint32_t quads = GetQuadCountPerSide();
    if (quads == 0)
        return;

    maxX = std::min(maxX, quads - 1);
    maxZ = std::min(maxZ, quads - 1);
    minX = std::min(minX, maxX);
    minZ = std::min(minZ, maxZ);

    m_PhysicsHeightDirtyRect.Expand(minX, minZ, std::min(maxX + 1, m_HeightResolution - 1), std::min(maxZ + 1, m_HeightResolution - 1));
    ++m_HoleRevision;
    m_AssetDirty = true;
}

void TerrainAsset::MarkAllHolesDirty()
{
    uint32_t quads = GetQuadCountPerSide();
    if (quads > 0)
        MarkHolesDirty(0, 0, quads - 1, quads - 1);
}

void TerrainAsset::MarkSplatsDirty(uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ)
{
    if (m_SplatResolution == 0)
        return;

    maxX = std::min(maxX, m_SplatResolution - 1);
    maxZ = std::min(maxZ, m_SplatResolution - 1);
    minX = std::min(minX, maxX);
    minZ = std::min(minZ, maxZ);

    m_RenderSplatDirtyRect.Expand(minX, minZ, maxX, maxZ);
    ++m_SplatRevision;
    m_AssetDirty = true;
}

void TerrainAsset::MarkAllSplatsDirty()
{
    if (m_SplatResolution > 0)
        MarkSplatsDirty(0, 0, m_SplatResolution - 1, m_SplatResolution - 1);
}

json TerrainAsset::SerializeMetadataJson() const
{
    json j;
    json layersArr = json::array();
    for (const auto& layer : m_Layers)
        layersArr.push_back(layer.Serialize());
    j["layers"] = std::move(layersArr);
    j["layerTextureFilter"] = static_cast<int>(m_LayerTextureFilter);

    json grassArr = json::array();
    for (const auto& proto : m_GrassPrototypes)
        grassArr.push_back(proto.Serialize());
    j["grassPrototypes"] = std::move(grassArr);

    json treeArr = json::array();
    for (const auto& proto : m_TreePrototypes)
        treeArr.push_back(proto.Serialize());
    j["treePrototypes"] = std::move(treeArr);

    return j;
}

void TerrainAsset::DeserializeMetadataJson(const json& j)
{
    if (j.contains("layers") && j["layers"].is_array())
    {
        const auto& arr = j["layers"];
        for (size_t i = 0; i < std::min(arr.size(), MAX_TERRAIN_LAYERS); ++i)
        {
            m_Layers[i].Deserialize(arr[i]);
        }
    }

    int filterInt = j.value("layerTextureFilter", static_cast<int>(TextureFilter::Default));
    filterInt = std::clamp(filterInt, static_cast<int>(TextureFilter::Default), static_cast<int>(TextureFilter::LinearMipmap));
    m_LayerTextureFilter = static_cast<TextureFilter>(filterInt);

    m_GrassPrototypes.clear();
    if (j.contains("grassPrototypes") && j["grassPrototypes"].is_array())
    {
        for (const auto& item : j["grassPrototypes"])
        {
            if (m_GrassPrototypes.size() >= MAX_TERRAIN_GRASS_PROTOTYPES)
                break;
            TerrainGrassPrototype proto;
            proto.Deserialize(item);
            m_GrassPrototypes.push_back(std::move(proto));
        }
    }

    m_TreePrototypes.clear();
    if (j.contains("treePrototypes") && j["treePrototypes"].is_array())
    {
        for (const auto& item : j["treePrototypes"])
        {
            if (m_TreePrototypes.size() >= MAX_TERRAIN_TREE_PROTOTYPES)
                break;
            TerrainTreePrototype proto;
            proto.Deserialize(item);
            m_TreePrototypes.push_back(std::move(proto));
        }
    }
}

void TerrainAsset::RebuildDependencies()
{
    ClearDependencies();
    auto tryAdd = [this](const AssetUUID& id) {
        if (!id.IsValid()) return;
        const auto& deps = GetDependencies();
        if (std::find(deps.begin(), deps.end(), id) == deps.end())
            AddDependency(id);
    };

    for (const auto& l : m_Layers)
    {
        tryAdd(l.albedoTextureUUID);
        tryAdd(l.normalTextureUUID);
        tryAdd(l.armTextureUUID);
        tryAdd(l.roughnessTextureUUID);
        tryAdd(l.metallicTextureUUID);
        tryAdd(l.heightTextureUUID);
    }

    for (const auto& g : m_GrassPrototypes)
    {
        tryAdd(g.prefabUUID);
        tryAdd(g.meshUUID);
        tryAdd(g.albedoTextureUUID);
        tryAdd(g.materialUUID);
    }

    for (const auto& t : m_TreePrototypes)
    {
        tryAdd(t.prefabUUID);
        tryAdd(t.meshUUID);
        tryAdd(t.materialUUID);
    }
}

void TerrainAsset::CopyFrom(const TerrainAsset& other)
{
    m_HeightResolution = other.m_HeightResolution;
    m_SplatResolution = other.m_SplatResolution;
    m_GrassResolution = other.m_GrassResolution;
    m_WorldWidth = other.m_WorldWidth;
    m_WorldLength = other.m_WorldLength;
    m_MaxHeight = other.m_MaxHeight;

    m_Heights = other.m_Heights;
    m_HoleMask = other.m_HoleMask;
    m_SplatMaps = other.m_SplatMaps;
    m_Layers = other.m_Layers;
    m_LayerTextureFilter = other.m_LayerTextureFilter;
    m_GrassPrototypes = other.m_GrassPrototypes;
    m_GrassDensityMaps = other.m_GrassDensityMaps;
    m_TreePrototypes = other.m_TreePrototypes;
    m_TreeInstances = other.m_TreeInstances;

    MarkAllHeightsDirty();
    MarkAllHolesDirty();
    MarkAllSplatsDirty();
    ++m_LayerRevision;
    ++m_GrassRevision;
    MarkTreeSourcesDirty();
    m_AssetDirty = false;
}

}
