#include "rvelapch.h"
#include "Impostors.h"
#include "Renderer/RenderContext.h"
#include "Renderer/RenderFrame.h"
#include "Renderer/Renderer.h"
#include "Renderer/TerrainCache.h"
#include "Core/Profiler.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <tuple>
#include <unordered_map>

namespace rv::Impostors {
namespace {
constexpr int ViewsPerStep = 8;

struct Part
{
    GPUMesh* mesh = nullptr;
    glm::mat4 local{1.0f};
    MaterialData data;
    GLuint sampler = 0;
    std::array<GLuint, 6> maps{};
};
struct Card
{
    glm::mat4 model;
    glm::vec4 fade;
    glm::uvec4 ids;
};
static_assert(sizeof(Card) == 96);
struct Batch
{
    uint64_t uploaded = 0;
    GLuint buffer = 0;
    std::vector<Card> cards;
};
template<typename T>
Group DrawGroup(const T& obj)
{
    if (obj.impostorPixelDepth) return Group::Depth;
    return obj.impostorParallax ? Group::Parallax : Group::Fast;
}

struct Atlas
{
    GLuint maps[3]{};
    glm::vec4 bounds{};
    MaterialData style;
    uint64_t used = 0;
    Quality quality{};
    int completed = 0;
    std::array<Batch, static_cast<size_t>(Group::All)> batches;
    Batch& batch(Group group) { return batches[static_cast<size_t>(group)]; }
    void Release()
    {
        glDeleteTextures(3, maps);
        for (auto& b : batches) if (b.buffer) glDeleteBuffers(1, &b.buffer);
    }
};
std::map<std::string, Atlas> atlases;
std::unordered_map<const TerrainTreePrototype*, Atlas*> trees;
uint64_t tick = 0, revision = 1;
GLuint vao = 0;
bool baked = false;

bool Supported(const MaterialData& d)
{
    return (d.shadingMode == ShadingMode::Lit || d.shadingMode == ShadingMode::Toon) &&
        !d.customShaderUUID.IsValid() && d.billboardMode == BillboardMode::Disabled &&
        d.transparencyMode != TransparencyMode::Alpha && !d.useTriplanar &&
        !d.subsurfScatterEnabled && !(d.useHeightMap && d.heightTextureUUID.IsValid()) &&
        !(d.useEmissiveMap && d.emissiveTextureUUID.IsValid());
}

bool Bake(Atlas& atlas, const std::vector<Part>& parts, Shader& shader)
{
    RV_PROFILE_GPU("Geometry / Impostor Bake");
    AABB box;
    for (const auto& p : parts)
    {
        if (!p.mesh->localAABB.IsValid()) return false;
        const auto b = p.mesh->localAABB.CalculateWorldAABB(p.local);
        box.Expand(b.min);
        box.Expand(b.max);
    }
    const float radius = glm::length(box.Size()) * 0.52f;
    if (!(radius > 1e-5f)) return false;
    atlas.bounds = glm::vec4(box.Center(), radius);
    atlas.style = parts.front().data;
    const auto& spec = atlas.quality;
    const int Side = spec.side, Views = spec.grid * spec.grid;
    GLuint fbo = 0, depth = 0;
    glCreateFramebuffers(1, &fbo);
    // Transient layered depth is not retained in the atlas cache.
    glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &depth);
    glTextureStorage3D(depth, 1, GL_DEPTH_COMPONENT24, Side, Side, ViewsPerStep);
    glNamedFramebufferTexture(fbo, GL_DEPTH_ATTACHMENT, depth, 0);
    if (!atlas.completed) glCreateTextures(GL_TEXTURE_2D_ARRAY, 3, atlas.maps);
    // Alias only this step's layers, so depth storage never exceeds 2 MiB.
    GLuint layers[3]{};
    glGenTextures(3, layers);
    const GLenum targets[] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2 };
    for (int i = 0; i < 3; ++i)
    {
        GLuint tex = atlas.maps[i];
        if (!atlas.completed)
        {
            glTextureStorage3D(tex, spec.levels, GL_RGBA8, Side, Side, Views);
            glTextureParameteri(tex, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTextureParameteri(tex, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTextureParameteri(tex, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            // Keep at least 8x8 texels so sparse crowns survive the alpha test.
            glTextureParameterf(tex, GL_TEXTURE_MAX_LOD, float(spec.levels - 4));
        }
        glTextureView(layers[i], GL_TEXTURE_2D_ARRAY, tex, GL_RGBA8, 0, 1,
            atlas.completed, ViewsPerStep);
        glNamedFramebufferTexture(fbo, targets[i], layers[i], 0);
    }
    glNamedFramebufferDrawBuffers(fbo, 3, targets);
    const bool complete = glCheckNamedFramebufferStatus(fbo, GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (complete)
    {
        // Called before GeometryPass binds and clears the scene G-buffer.
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glViewport(0, 0, Side, Side);
        glDisable(GL_BLEND);
        glDisable(GL_SCISSOR_TEST);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        const GLfloat clear[4]{};
        for (int i = 0; i < 3; ++i) glClearBufferfv(GL_COLOR, i, clear);
        glClear(GL_DEPTH_BUFFER_BIT);
        shader.use();
        shader.setInt("u_ViewGrid", spec.grid);
        shader.setInt("u_FirstSlice", atlas.completed);
        shader.setVec4("u_Bounds", atlas.bounds);
        for (const auto& p : parts)
        {
            const auto& d = p.data;
            if (d.shadingMode == ShadingMode::Toon) atlas.style = d;
            if (d.cullMode == CullMode::Disabled) glDisable(GL_CULL_FACE);
            else
            {
                glEnable(GL_CULL_FACE);
                glCullFace(d.cullMode == CullMode::Back ? GL_BACK : GL_FRONT);
            }
            shader.setMat4("u_Local", p.local);
            shader.setVec4("u_UV", glm::vec4(d.UVScale, d.UVOffset));
            shader.setVec4("u_Color", d.albedoColor);
            shader.setVec4("u_ARM", glm::vec4(d.ao, d.roughness, d.metallic, d.normalScale));
            shader.setFloat("u_Cutoff", d.transparencyMode == TransparencyMode::Opaque ? -1.0f : d.alphaCutoff);
            shader.setBool("u_Toon", d.shadingMode == ShadingMode::Toon);
            int mask = 0;
            for (GLuint i = 0; i < p.maps.size(); ++i)
            {
                if (p.maps[i]) mask |= 1 << i;
                glBindTextureUnit(i, p.maps[i]);
                glBindSampler(i, p.sampler);
            }
            shader.setInt("u_Maps", mask);
            p.mesh->Bind();
            const auto& lods = p.mesh->lods;
            const GLuint count = lods.empty() ? p.mesh->indexCount : lods.front().indexCount;
            const uintptr_t offset = lods.empty() ? 0 : lods.front().indexOffset * sizeof(GLuint);
            glDrawElementsInstanced(GL_TRIANGLES, count, GL_UNSIGNED_INT, reinterpret_cast<const void*>(offset), ViewsPerStep);
        }
        glBindVertexArray(0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        for (int i = 0; i < 6; ++i) { glBindSampler(i, 0); glBindTextureUnit(i, 0); }
        atlas.completed += ViewsPerStep;
        if (atlas.completed == Views)
            for (GLuint tex : atlas.maps) glGenerateTextureMipmap(tex);
    }
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(3, layers);
    glDeleteTextures(1, &depth);
    return complete;
}

Atlas* Acquire(const std::vector<Part>& parts, int quality)
{
    const auto& spec = presets[std::clamp(quality, 0, 3)];
    const int Views = spec.grid * spec.grid;
    if (parts.empty()) return nullptr;
    auto& bake = ShaderManager::Get("ImpostorBake");
    if (!bake.ID)
        return nullptr;
    // Share by render inputs, including prefab part transforms, not by entity.
    std::string key;
    auto add = [&](const auto& value) { key.append(reinterpret_cast<const char*>(&value), sizeof(value)); };
    add(bake.ID); add(spec.side); add(spec.grid);
    for (const auto& p : parts)
    {
        const auto& d = p.data;
        if (!p.mesh || !p.mesh->indexCount || !Supported(d) ||
            (d.useAlbedoMap && d.albedoTextureUUID.IsValid() && !p.maps[0])) return nullptr;
        add(p.mesh); add(p.mesh->VAO.getID()); add(p.local); add(p.maps); add(p.sampler);
        add(d.shadingMode); add(d.cullMode); add(d.receiveShadows); add(d.transparencyMode);
        add(d.alphaCutoff); add(d.albedoColor); add(d.UVScale); add(d.UVOffset);
        add(d.ao); add(d.roughness); add(d.metallic); add(d.normalScale);
        add(d.toonShadeColor); add(d.toonThreshold); add(d.toonSmoothness);
        add(d.toonSpecularStrength); add(d.toonRimColor); add(d.toonRimStrength);
    }
    auto it = atlases.find(key);
    if (it == atlases.end())
    {
        if (baked) return nullptr;
        int required = spec.mib;
        for (const auto& item : atlases) required += item.second.quality.mib;
        while (required > budgetMiB)
        {
            auto oldest = std::min_element(atlases.begin(), atlases.end(),
                [](const auto& a, const auto& b) { return a.second.used < b.second.used; });
            if (oldest->second.used + 2 >= tick) return nullptr;
            required -= oldest->second.quality.mib;
            oldest->second.Release();
            atlases.erase(oldest);
        }
        it = atlases.try_emplace(std::move(key)).first;
        it->second.quality = spec;
    }
    it->second.used = tick;
    if (it->second.completed < Views)
    {
        if (baked) return nullptr;
        baked = true;
        if (!Bake(it->second, parts, bake))
        {
            it->second.Release();
            atlases.erase(it);
            return nullptr;
        }
    }
    return it->second.completed == Views ? &it->second : nullptr;
}

GLuint TextureID(bool enabled, const Ref<TextureAsset>& texture)
{
    if (!enabled || !texture || !texture->IsValid()) return 0;
    return Renderer::GetResourceManager().GetOrUploadTexture(texture).GetID();
}

Atlas* PreparePrototype(const TerrainTreeProtoCache& proto, int quality)
{
    std::vector<Part> parts;
    for (const auto& src : proto.parts)
    {
        auto& p = parts.emplace_back();
        p.mesh = src.gpuMesh.get();
        p.local = src.localTransform;
        if (const auto& m = src.materialInstance)
        {
            p.data = m->ResolveMaterialData();
            // Instanced terrain trees do not use the mesh subsurface pass.
            // A leaf override must not disqualify the entire prefab.
            p.data.subsurfScatterEnabled = false;
            // treeInstancedPBR treats every non-opaque prop as a cutout.
            // Match that path without changing blended MeshRenderer materials.
            if (p.data.transparencyMode == TransparencyMode::Alpha)
                p.data.transparencyMode = TransparencyMode::AlphaScissor;
            p.sampler = m->GetSampler().GetID();
            p.maps = { TextureID(m->UsesAlbedoMap(), m->GetAlbedoTexture()),
                TextureID(m->UsesNormalMap(), m->GetNormalTexture()),
                TextureID(m->GetUseARMMap(), m->GetARMTexture()),
                TextureID(m->UsesAOMap(), m->GetAOTexture()),
                TextureID(m->UsesRoughnessMap(), m->GetRoughnessTex()),
                TextureID(m->UsesMetallicMap(), m->GetMetallicTexture()) };
        }
        else p.data.albedoColor = glm::vec4(0.62f, 0.58f, 0.52f, 1.0f);
    }
    return Acquire(parts, quality);
}
} // namespace

float MeshFade(float distance, float start)
{
    return 1.0f - glm::smoothstep(start, start + glm::clamp(start * 0.12f, 1.0f, 12.0f), distance);
}

void Prepare(const RenderContext& ctx, RenderFrame& frame)
{
    ++tick;
    baked = false;
    for (auto& [key, a] : atlases)
        for (auto& b : a.batches) b.cards.clear();
    // Check only the requested shader variants, once per frame.
    int available[3]{};
    auto supportedGroup = [&](Group group) {
        int& status = available[static_cast<size_t>(group)];
        if (!status)
        {
            const std::string suffix = group == Group::Fast ? "Fast" : group == Group::Parallax ? "Parallax" : "";
            status = (ShaderManager::Get("ImpostorGeometry" + suffix).ID &&
                      ShaderManager::Get("ImpostorLighting" + suffix).ID) ? 1 : -1;
        }
        return status > 0;
    };
    auto previous = std::move(trees);
    trees.clear();
    if (ctx.camera && ctx.camera->ProjectionType == Camera::Projection::Perspective)
    {
        for (const auto& cmd : frame.terrainCommands)
        {
            if (!cmd.asset || !cmd.terrain || !cmd.terrain->drawTrees || !cmd.transform) continue;
            const auto& prototypes = cmd.asset->GetTreePrototypes();
            TerrainGPUData* gpu = nullptr;
            for (size_t i = 0; i < prototypes.size(); ++i)
            {
                const auto& proto = prototypes[i];
                if (proto.impostorDistance <= 0 || proto.impostorDistance >= proto.maxDistance) continue;
                if (!supportedGroup(DrawGroup(proto))) continue;
                if (!gpu) gpu = TerrainCache::Get().PrepareTerrain(cmd.asset);
                if (!gpu || i >= gpu->treeProtoCache.size()) break;
                if (auto* atlas = PreparePrototype(gpu->treeProtoCache[i], proto.impostorQuality)) trees.emplace(&proto, atlas);
            }
        }
        std::map<std::tuple<const GPUMesh*, const GPUMaterial*, int>, Atlas*> resolved;
        for (auto& cmd : frame.opaqueCommands)
        {
            if (cmd.impostorDistance <= 0 || !cmd.mesh || !cmd.material || !cmd.indexCount) continue;
            const float distance = std::sqrt(cmd.distanceToCamera);
            if (distance <= cmd.impostorDistance || !supportedGroup(DrawGroup(cmd))) continue;
            const auto& mat = *cmd.material;
            if (mat.customShaderSet || !Supported(mat.data)) continue;
            auto [entry, first] = resolved.try_emplace(std::make_tuple(cmd.mesh.get(), &mat, cmd.impostorQuality), nullptr);
            if (first)
            {
                Part p;
                p.mesh = cmd.mesh.get();
                p.sampler = mat.samplerID;
                p.data = mat.data;
                p.maps = { mat.albedoTexID, mat.normalTexID, mat.armTexID, mat.aoTexID, mat.roughnessTexID, mat.metallicTexID };
                entry->second = Acquire({p}, cmd.impostorQuality);
            }
            auto* atlas = entry->second;
            if (!atlas) continue;
            const float visibility = cmd.visibilityFade;
            cmd.visibilityFade *= MeshFade(distance, cmd.impostorDistance);
            atlas->batch(DrawGroup(cmd)).cards.push_back({cmd.worldMatrix, glm::vec4(cmd.visibilityFade,visibility,0,0),
                glm::uvec4(cmd.entityId, mat.data.receiveShadows, cmd.impostorParallax, 0)});
            if (cmd.visibilityFade <= 0) cmd.indexCount = 0;
        }
    }
    if (trees != previous) ++revision;
}

uint64_t Revision() { return revision; }
bool Ready(const TerrainTreePrototype& proto) { return trees.find(&proto) != trees.end(); }

void Submit(const TerrainTreePrototype& proto, const glm::mat4& model, uint32_t entity,
    float meshFade, float visibility, bool receiveShadows)
{
    auto it = trees.find(&proto);
    if (it == trees.end()) return;
    it->second->batch(DrawGroup(proto)).cards.push_back({model, glm::vec4(meshFade,visibility,0,0),
        glm::uvec4(entity, receiveShadows && it->second->style.receiveShadows, proto.impostorParallax, 0)});
}

bool HasDraws(Group group)
{
    for (auto& [key, a] : atlases)
        for (auto g : groups)
            if ((group == Group::All || group == g) && !a.batch(g).cards.empty()) return true;
    return false;
}

void Draw(Shader& shader, RenderFrame& frame, bool lighting, Group group)
{
    if (!vao) glCreateVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glDisable(GL_CULL_FACE);
    shader.use();
    for (auto& [key, a] : atlases)
    {
        auto& b = a.batch(group);
        if (b.cards.empty()) continue;
        if (!b.buffer) glCreateBuffers(1, &b.buffer);
        if (b.uploaded != tick)
        {
            glNamedBufferData(b.buffer, b.cards.size() * sizeof(Card), b.cards.data(), GL_STREAM_DRAW);
            b.uploaded = tick;
        }
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, b.buffer);
        for (int i = 0; i < 3; ++i)
        {
            glBindSampler(i, 0);
            glBindTextureUnit(i, a.maps[i]);
        }
        shader.setInt("u_ViewGrid", a.quality.grid);
        shader.setVec4("u_Bounds", a.bounds);
        if (lighting)
        {
            const auto& d = a.style;
            shader.setVec3("toonShadeColor", d.toonShadeColor);
            shader.setFloat("toonThreshold", d.toonThreshold);
            shader.setFloat("toonSmoothness", d.toonSmoothness);
            shader.setFloat("toonSpecularStrength", d.toonSpecularStrength);
            shader.setVec3("toonRimColor", d.toonRimColor);
            shader.setFloat("toonRimStrength", d.toonRimStrength);
            frame.stats.RecordDraw(6, static_cast<uint32_t>(b.cards.size()));
        }
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(b.cards.size()));
    }
    glBindVertexArray(0);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, 0);
    for (int i = 0; i < 3; ++i) glBindTextureUnit(i, 0);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    frame.stateCache.Reset();
}

void Clear()
{
    for (auto& [key, a] : atlases)
    {
        a.Release();
    }
    atlases.clear();
    trees.clear();
    ++revision;
    if (vao) glDeleteVertexArrays(1, &vao);
    vao = 0;
}
} // namespace rv::Impostors
