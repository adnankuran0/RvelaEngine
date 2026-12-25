#include "editorpch.h"
#include "PreviewRenderer.h"

#include "Asset/AssetManager.h"
#include "Asset/AssetRegistry.h"
#include "Asset/Types/MaterialAsset.h"
#include "Asset/Types/PrefabAsset.h"
#include "Asset/Types/ShaderAsset.h"
#include "Asset/Types/TextureAsset.h"
#include "Core/Log.h"
#include "EditorUtils.h"
#include "Math/AABB.h"
#include "Renderer/GPUMaterial.h"
#include "Renderer/GPUMesh.h"
#include "Renderer/GPUResourceManager.h"
#include "Renderer/MaterialBinder.h"
#include "Renderer/MaterialInstance.h"
#include "Renderer/ReflectionProbeManager.h"
#include "Renderer/RenderStateCache.h"
#include "Renderer/RenderTypes.h"
#include "Renderer/Renderer.h"
#include "Renderer/Shader.h"
#include "Renderer/ShaderManager.h"
#include "Renderer/UniformBuffer.h"
#include "Scene/Components/MaterialComponent.h"
#include "Scene/Components/MeshRendererComponent.h"
#include "Scene/Components/SceneTreeComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/PrefabUtility.h"
#include "Scene/Scene.h"

#include <GLFW/glfw3.h>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace rv {

namespace {

constexpr float kCameraFovDeg = 35.0f;
constexpr float kPreviewExposure = 1.0f;
constexpr float kStudioIblIntensity = 0.55f;
constexpr float kStudioAmbientIntensity = 0.15f;
constexpr int kIrradianceSize = 32;
constexpr int kPrefilterSize = 128;
constexpr int kPrefilterMipLevels = 8;
constexpr int kBrdfLutSize = 128;

constexpr int kDirShadowSlot = 6;
constexpr int kPointShadowSlot = 7;
constexpr int kIrradianceSlot = 8;
constexpr int kPrefilterSlot = 9;
constexpr int kBrdfLutSlot = 10;
constexpr int kSsaoSlot = 11;
constexpr int kArmSlot = 12;
constexpr int kEmissiveSlot = 18;
constexpr int kSpotShadowSlot = 13;
constexpr int kContactShadowSlot = 17;
constexpr int kReflectionProbeSlot = 28;

const char* kTonemapVertSrc = R"(
#version 460 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
out vec2 v_UV;
void main()
{
    v_UV = aUV;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

const char* kTonemapFragSrc = R"(
#version 460 core
out vec4 FragColor;
in vec2 v_UV;

layout(binding = 0) uniform sampler2D u_HDRTexture;
uniform float u_Exposure = 1.0;

vec3 ACESFilm(vec3 x)
{
    x = max(x, vec3(0.0));
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main()
{
    vec4 hdr = texture(u_HDRTexture, vec2(v_UV.x, 1.0 - v_UV.y));
    if (hdr.a <= 1e-4)
    {
        FragColor = vec4(0.0);
        return;
    }

    vec3 straight = hdr.rgb / hdr.a;
    straight = clamp(straight, vec3(0.0), vec3(65504.0));
    vec3 mapped = ACESFilm(straight * u_Exposure);
    mapped = pow(max(mapped, vec3(0.0)), vec3(1.0 / 2.2));
    FragColor = vec4(mapped, clamp(hdr.a, 0.0, 1.0));
}
)";

struct GLStateGuard
{
    GLint drawFBO = 0;
    GLint readFBO = 0;
    GLint viewport[4] = { 0, 0, 0, 0 };
    GLint program = 0;
    GLint vao = 0;
    GLboolean blendEnabled = GL_FALSE;
    GLint blendSrcRGB = GL_ONE;
    GLint blendDstRGB = GL_ZERO;
    GLint blendSrcAlpha = GL_ONE;
    GLint blendDstAlpha = GL_ZERO;
    GLint blendEqRGB = GL_FUNC_ADD;
    GLint blendEqAlpha = GL_FUNC_ADD;
    GLboolean depthTest = GL_FALSE;
    GLint depthFunc = GL_LESS;
    GLboolean depthMask = GL_TRUE;
    GLboolean cullFace = GL_FALSE;
    GLint cullMode = GL_BACK;
    GLboolean colorMask[4] = { GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE };
    GLint activeTexture = GL_TEXTURE0;
    GLint boundTex2D = 0;
    std::array<GLint, 4> uboBindings{ 0, 0, 0, 0 };

    GLStateGuard()
    {
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFBO);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFBO);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        blendEnabled = glIsEnabled(GL_BLEND);
        glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRGB);
        glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRGB);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcAlpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstAlpha);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &blendEqRGB);
        glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &blendEqAlpha);
        depthTest = glIsEnabled(GL_DEPTH_TEST);
        glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
        cullFace = glIsEnabled(GL_CULL_FACE);
        glGetIntegerv(GL_CULL_FACE_MODE, &cullMode);
        glGetBooleanv(GL_COLOR_WRITEMASK, colorMask);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &boundTex2D);
        for (GLuint i = 0; i < 4; ++i)
            glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, i, &uboBindings[i]);
    }

    ~GLStateGuard()
    {
        for (GLuint i = 0; i < 4; ++i)
            glBindBufferBase(GL_UNIFORM_BUFFER, i, static_cast<GLuint>(uboBindings[i]));

        glColorMask(colorMask[0], colorMask[1], colorMask[2], colorMask[3]);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

        if (cullFace) glEnable(GL_CULL_FACE);
        else glDisable(GL_CULL_FACE);
        glCullFace(static_cast<GLenum>(cullMode));

        if (depthTest) glEnable(GL_DEPTH_TEST);
        else glDisable(GL_DEPTH_TEST);
        glDepthFunc(static_cast<GLenum>(depthFunc));
        glDepthMask(depthMask);

        if (blendEnabled) glEnable(GL_BLEND);
        else glDisable(GL_BLEND);
        glBlendEquationSeparate(static_cast<GLenum>(blendEqRGB), static_cast<GLenum>(blendEqAlpha));
        glBlendFuncSeparate(static_cast<GLenum>(blendSrcRGB), static_cast<GLenum>(blendDstRGB),
            static_cast<GLenum>(blendSrcAlpha), static_cast<GLenum>(blendDstAlpha));

        glBindVertexArray(static_cast<GLuint>(vao));
        glUseProgram(static_cast<GLuint>(program));
        glActiveTexture(static_cast<GLenum>(activeTexture));
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(boundTex2D));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFBO));
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawFBO));
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    }
};

glm::vec3 CubemapFaceDir(int face, float u, float v)
{
    switch (face)
    {
    case 0: return glm::normalize(glm::vec3(1.0f, -v, -u));
    case 1: return glm::normalize(glm::vec3(-1.0f, -v, u));
    case 2: return glm::normalize(glm::vec3(u, 1.0f, v));
    case 3: return glm::normalize(glm::vec3(u, -1.0f, -v));
    case 4: return glm::normalize(glm::vec3(u, -v, 1.0f));
    case 5: return glm::normalize(glm::vec3(-u, -v, -1.0f));
    default: return glm::vec3(0.0f, 1.0f, 0.0f);
    }
}

glm::vec3 SampleStudioEnv(const glm::vec3& dir, float roughness)
{
    const float y = std::clamp(dir.y, -1.0f, 1.0f);
    const float upBlend = y * 0.5f + 0.5f;

    const glm::vec3 groundCol(0.11f, 0.12f, 0.14f);
    const glm::vec3 horizonCol(0.30f, 0.32f, 0.36f);
    const glm::vec3 skyCol(0.54f, 0.56f, 0.62f);

    glm::vec3 base = (y >= 0.0f)
        ? glm::mix(horizonCol, skyCol, std::pow(y, 0.65f))
        : glm::mix(horizonCol, groundCol, std::pow(-y, 0.65f));

    const float sharpness = std::max(1.5f, 42.0f * std::pow(1.0f - roughness, 2.5f));
    const float panelScale = glm::mix(1.0f, 0.15f, roughness);

    const glm::vec3 keyDir = glm::normalize(glm::vec3(0.58f, 0.72f, 0.38f));
    const glm::vec3 fillDir = glm::normalize(glm::vec3(-0.75f, 0.28f, 0.60f));
    const glm::vec3 rimDir = glm::normalize(glm::vec3(-0.42f, 0.56f, -0.71f));
    const glm::vec3 overheadDir = glm::normalize(glm::vec3(0.0f, 1.0f, 0.12f));

    const float keyLob = std::pow(std::max(glm::dot(dir, keyDir), 0.0f), sharpness);
    const float fillLob = std::pow(std::max(glm::dot(dir, fillDir), 0.0f), sharpness * 0.55f);
    const float rimLob = std::pow(std::max(glm::dot(dir, rimDir), 0.0f), sharpness * 0.75f);
    const float topLob = std::pow(std::max(glm::dot(dir, overheadDir), 0.0f), sharpness * 0.35f);

    glm::vec3 studio = base;
    studio += glm::vec3(2.2f, 2.15f, 2.05f) * keyLob * panelScale;
    studio += glm::vec3(0.85f, 0.92f, 1.05f) * fillLob * panelScale;
    studio += glm::vec3(1.25f, 1.30f, 1.40f) * rimLob * panelScale;
    studio += glm::vec3(0.55f, 0.57f, 0.62f) * topLob * panelScale;

    return glm::mix(studio, glm::vec3(0.32f, 0.33f, 0.36f) + glm::vec3(0.18f) * upBlend, roughness * 0.55f);
}

AssetUUID ResolveAssetUUID(const std::filesystem::path& path)
{
    AssetRegistry& registry = AssetManager::Get().GetRegistry();
    AssetUUID uuid = registry.GetUUID(path);
    if (!uuid.IsValid())
    {
        uuid = EditorUtils::ReadUUIDFromMeta(path.string());
        if (uuid.IsValid())
            registry.RegisterPath(uuid, path);
    }
    return uuid;
}

} // namespace

struct PreviewRenderer::Impl
{
    GLuint propPreview = 0;
    PropPreviewParams propParams{};
    bool initialized = false;
    bool initFailed = false;

    GLuint msaaFBO = 0;
    GLuint msaaColorRBO = 0;
    GLuint msaaDepthRBO = 0;

    GLuint resolveFBO = 0;
    GLuint resolveColorTex = 0;

    GLuint ldrScratchFBO = 0;

    GLuint sphereVAO = 0;
    GLuint sphereVBO = 0;
    GLuint sphereEBO = 0;
    GLsizei sphereIndexCount = 0;

    GLuint quadVAO = 0;
    GLuint quadVBO = 0;

    Shader tonemapShader;

    GLuint studioIrradianceMap = 0;
    GLuint studioPrefilterMap = 0;
    GLuint brdfLutTex = 0;
    GLuint dummyBlack2D = 0;
    GLuint dummyShadowArray = 0;
    GLuint dummyPointShadowArray = 0;
    GLuint dummyProbeArray = 0;

    std::unique_ptr<UniformBuffer> cameraUBO;
    std::unique_ptr<UniformBuffer> lightUBO;
    std::unique_ptr<UniformBuffer> probeUBO;

    std::shared_ptr<GPUMaterial> defaultMaterial;

    bool EnsureInitialized()
    {
        if (initialized)
            return true;
        if (initFailed)
            return false;
        if (glfwGetCurrentContext() == nullptr)
            return false;

        GLStateGuard guard;

        glGenFramebuffers(1, &msaaFBO);
        glBindFramebuffer(GL_FRAMEBUFFER, msaaFBO);

        glGenRenderbuffers(1, &msaaColorRBO);
        glBindRenderbuffer(GL_RENDERBUFFER, msaaColorRBO);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, MsaaSamples, GL_RGBA16F, PreviewSize, PreviewSize);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msaaColorRBO);

        glGenRenderbuffers(1, &msaaDepthRBO);
        glBindRenderbuffer(GL_RENDERBUFFER, msaaDepthRBO);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, MsaaSamples, GL_DEPTH24_STENCIL8, PreviewSize, PreviewSize);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, msaaDepthRBO);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            LOG_ERROR("[PreviewRenderer] MSAA HDR framebuffer incomplete.");
            Cleanup();
            initFailed = true;
            return false;
        }

        glGenFramebuffers(1, &resolveFBO);
        glBindFramebuffer(GL_FRAMEBUFFER, resolveFBO);

        glGenTextures(1, &resolveColorTex);
        glBindTexture(GL_TEXTURE_2D, resolveColorTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, PreviewSize, PreviewSize, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, resolveColorTex, 0);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            LOG_ERROR("[PreviewRenderer] Resolve HDR framebuffer incomplete.");
            Cleanup();
            initFailed = true;
            return false;
        }

        glGenFramebuffers(1, &ldrScratchFBO);

        std::string combinedSource = std::string("#shader vertex\n") + kTonemapVertSrc + "\n#shader fragment\n" + kTonemapFragSrc;
        if (!tonemapShader.InitFromSource("PreviewTonemap", combinedSource))
        {
            LOG_ERROR("[PreviewRenderer] Failed to compile tonemap shader: {}", tonemapShader.GetLastCompileLog());
            Cleanup();
            initFailed = true;
            return false;
        }

        CreateFullscreenQuad();
        CreateUVSphere(40, 64);

        CreateStudioIBL();
        CreateDummyTextures();

        cameraUBO = std::make_unique<UniformBuffer>(sizeof(CameraUBOData), 0);
        lightUBO = std::make_unique<UniformBuffer>(sizeof(LightUBOData), 1);
        probeUBO = std::make_unique<UniformBuffer>(sizeof(GPUReflectionProbeUBO), 2);

        GPUReflectionProbeUBO emptyProbes{};
        emptyProbes.probeCount = 0;
        probeUBO->SetData(0, sizeof(GPUReflectionProbeUBO), &emptyProbes);

        MaterialInstance defaultInst;
        defaultMaterial = CompileLocalMaterial(defaultInst);

        initialized = true;
        return true;
    }

    void Cleanup()
    {
        bool hasGl = (glfwGetCurrentContext() != nullptr);
        if (hasGl && propPreview) glDeleteTextures(1, &propPreview);
        propPreview = 0;
        propParams = {};
        if (hasGl)
        {
            if (msaaFBO) glDeleteFramebuffers(1, &msaaFBO);
            if (msaaColorRBO) glDeleteRenderbuffers(1, &msaaColorRBO);
            if (msaaDepthRBO) glDeleteRenderbuffers(1, &msaaDepthRBO);
            if (resolveFBO) glDeleteFramebuffers(1, &resolveFBO);
            if (resolveColorTex) glDeleteTextures(1, &resolveColorTex);
            if (ldrScratchFBO) glDeleteFramebuffers(1, &ldrScratchFBO);

            if (sphereVAO) glDeleteVertexArrays(1, &sphereVAO);
            if (sphereVBO) glDeleteBuffers(1, &sphereVBO);
            if (sphereEBO) glDeleteBuffers(1, &sphereEBO);
            if (quadVAO) glDeleteVertexArrays(1, &quadVAO);
            if (quadVBO) glDeleteBuffers(1, &quadVBO);

            if (studioIrradianceMap) glDeleteTextures(1, &studioIrradianceMap);
            if (studioPrefilterMap) glDeleteTextures(1, &studioPrefilterMap);
            if (brdfLutTex) glDeleteTextures(1, &brdfLutTex);
            if (dummyBlack2D) glDeleteTextures(1, &dummyBlack2D);
            if (dummyShadowArray) glDeleteTextures(1, &dummyShadowArray);
            if (dummyPointShadowArray) glDeleteTextures(1, &dummyPointShadowArray);
            if (dummyProbeArray) glDeleteTextures(1, &dummyProbeArray);

            tonemapShader.Destroy();
        }

        msaaFBO = msaaColorRBO = msaaDepthRBO = 0;
        resolveFBO = resolveColorTex = ldrScratchFBO = 0;
        sphereVAO = sphereVBO = sphereEBO = 0;
        sphereIndexCount = 0;
        quadVAO = quadVBO = 0;
        studioIrradianceMap = studioPrefilterMap = brdfLutTex = 0;
        dummyBlack2D = dummyShadowArray = dummyPointShadowArray = dummyProbeArray = 0;

        cameraUBO.reset();
        lightUBO.reset();
        probeUBO.reset();
        defaultMaterial.reset();
        initialized = false;
    }

    void CreateFullscreenQuad()
    {
        static constexpr float kQuadVerts[] = {
            -1.0f,  1.0f,  0.0f, 1.0f,
            -1.0f, -1.0f,  0.0f, 0.0f,
             1.0f, -1.0f,  1.0f, 0.0f,
            -1.0f,  1.0f,  0.0f, 1.0f,
             1.0f, -1.0f,  1.0f, 0.0f,
             1.0f,  1.0f,  1.0f, 1.0f
        };

        glGenVertexArrays(1, &quadVAO);
        glGenBuffers(1, &quadVBO);
        glBindVertexArray(quadVAO);
        glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(kQuadVerts), kQuadVerts, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
        glBindVertexArray(0);
    }

    void CreateUVSphere(int stacks, int slices)
    {
        struct SphereVertex
        {
            glm::vec3 pos;
            glm::vec3 normal;
            glm::vec3 tangent;
            glm::vec2 uv;
        };

        std::vector<SphereVertex> vertices;
        vertices.reserve(static_cast<size_t>((stacks + 1) * (slices + 1)));

        const float pi = glm::pi<float>();
        const float twoPi = glm::two_pi<float>();

        for (int i = 0; i <= stacks; ++i)
        {
            const float v = static_cast<float>(i) / static_cast<float>(stacks);
            const float phi = v * pi;
            const float sinPhi = std::sin(phi);
            const float cosPhi = std::cos(phi);

            for (int j = 0; j <= slices; ++j)
            {
                const float u = static_cast<float>(j) / static_cast<float>(slices);
                const float theta = u * twoPi;

                const float rotTheta = theta - pi;
                const float x = sinPhi * std::sin(rotTheta);
                const float y = cosPhi;
                const float z = sinPhi * std::cos(rotTheta);

                glm::vec3 normal(x, y, z);
                glm::vec3 tangent(std::cos(rotTheta), 0.0f, -std::sin(rotTheta));
                if (glm::dot(tangent, tangent) < 1e-6f)
                    tangent = glm::vec3(1.0f, 0.0f, 0.0f);
                else
                    tangent = glm::normalize(tangent);

                SphereVertex vert;
                vert.pos = normal;
                vert.normal = normal;
                vert.tangent = tangent;
                vert.uv = glm::vec2(u, v);
                vertices.push_back(vert);
            }
        }

        std::vector<unsigned int> indices;
        indices.reserve(static_cast<size_t>(stacks * slices * 6));
        const int stride = slices + 1;
        for (int i = 0; i < stacks; ++i)
        {
            for (int j = 0; j < slices; ++j)
            {
                const unsigned int i0 = static_cast<unsigned int>(i * stride + j);
                const unsigned int i1 = static_cast<unsigned int>((i + 1) * stride + j);
                const unsigned int i2 = static_cast<unsigned int>(i * stride + j + 1);
                const unsigned int i3 = static_cast<unsigned int>((i + 1) * stride + j + 1);

                indices.push_back(i0);
                indices.push_back(i1);
                indices.push_back(i2);

                indices.push_back(i2);
                indices.push_back(i1);
                indices.push_back(i3);
            }
        }

        sphereIndexCount = static_cast<GLsizei>(indices.size());

        glGenVertexArrays(1, &sphereVAO);
        glGenBuffers(1, &sphereVBO);
        glGenBuffers(1, &sphereEBO);

        glBindVertexArray(sphereVAO);
        glBindBuffer(GL_ARRAY_BUFFER, sphereVBO);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(SphereVertex)), vertices.data(), GL_STATIC_DRAW);

        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sphereEBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(unsigned int)), indices.data(), GL_STATIC_DRAW);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(SphereVertex), (void*)offsetof(SphereVertex, pos));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(SphereVertex), (void*)offsetof(SphereVertex, normal));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(SphereVertex), (void*)offsetof(SphereVertex, tangent));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(SphereVertex), (void*)offsetof(SphereVertex, uv));

        glBindVertexArray(0);
    }

    void CreateStudioIBL()
    {
        glGenTextures(1, &studioIrradianceMap);
        glBindTexture(GL_TEXTURE_CUBE_MAP, studioIrradianceMap);
        std::vector<float> irrPixels(kIrradianceSize * kIrradianceSize * 3);
        for (int face = 0; face < 6; ++face)
        {
            for (int y = 0; y < kIrradianceSize; ++y)
            {
                const float v = (2.0f * (static_cast<float>(y) + 0.5f) / static_cast<float>(kIrradianceSize)) - 1.0f;
                for (int x = 0; x < kIrradianceSize; ++x)
                {
                    const float u = (2.0f * (static_cast<float>(x) + 0.5f) / static_cast<float>(kIrradianceSize)) - 1.0f;
                    const glm::vec3 dir = CubemapFaceDir(face, u, v);
                    const glm::vec3 c = SampleStudioEnv(dir, 1.0f);
                    const size_t idx = static_cast<size_t>((y * kIrradianceSize + x) * 3);
                    irrPixels[idx + 0] = c.r;
                    irrPixels[idx + 1] = c.g;
                    irrPixels[idx + 2] = c.b;
                }
            }
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGB16F, kIrradianceSize, kIrradianceSize, 0, GL_RGB, GL_FLOAT, irrPixels.data());
        }
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        glGenTextures(1, &studioPrefilterMap);
        glBindTexture(GL_TEXTURE_CUBE_MAP, studioPrefilterMap);
        glTexStorage2D(GL_TEXTURE_CUBE_MAP, kPrefilterMipLevels, GL_RGB16F, kPrefilterSize, kPrefilterSize);
        for (int mip = 0; mip < kPrefilterMipLevels; ++mip)
        {
            const int mipSize = std::max(1, kPrefilterSize >> mip);
            const float roughness = static_cast<float>(mip) / static_cast<float>(kPrefilterMipLevels - 1);
            std::vector<float> mipPixels(static_cast<size_t>(mipSize * mipSize * 3));

            for (int face = 0; face < 6; ++face)
            {
                for (int y = 0; y < mipSize; ++y)
                {
                    const float v = (2.0f * (static_cast<float>(y) + 0.5f) / static_cast<float>(mipSize)) - 1.0f;
                    for (int x = 0; x < mipSize; ++x)
                    {
                        const float u = (2.0f * (static_cast<float>(x) + 0.5f) / static_cast<float>(mipSize)) - 1.0f;
                        const glm::vec3 dir = CubemapFaceDir(face, u, v);
                        const glm::vec3 c = SampleStudioEnv(dir, roughness);
                        const size_t idx = static_cast<size_t>((y * mipSize + x) * 3);
                        mipPixels[idx + 0] = c.r;
                        mipPixels[idx + 1] = c.g;
                        mipPixels[idx + 2] = c.b;
                    }
                }
                glTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, mip, 0, 0, mipSize, mipSize, GL_RGB, GL_FLOAT, mipPixels.data());
            }
        }
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

        glGenTextures(1, &brdfLutTex);
        glBindTexture(GL_TEXTURE_2D, brdfLutTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, kBrdfLutSize, kBrdfLutSize, 0, GL_RG, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D, 0);

        Shader& brdfShader = ShaderManager::Get("BRDF");
        if (brdfShader.ID != 0)
        {
            glBindFramebuffer(GL_FRAMEBUFFER, ldrScratchFBO);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, brdfLutTex, 0);
            glViewport(0, 0, kBrdfLutSize, kBrdfLutSize);
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_CULL_FACE);
            glDisable(GL_BLEND);
            glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            brdfShader.use();
            glBindVertexArray(quadVAO);
            glDrawArrays(GL_TRIANGLES, 0, 6);
            glBindVertexArray(0);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
        }
    }

    void CreateDummyTextures()
    {
        const uint8_t whitePixel[4] = { 255, 255, 255, 255 };
        glGenTextures(1, &dummyBlack2D);
        glBindTexture(GL_TEXTURE_2D, dummyBlack2D);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, whitePixel);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindTexture(GL_TEXTURE_2D, 0);

        const float depthOne = 1.0f;
        glGenTextures(1, &dummyShadowArray);
        glBindTexture(GL_TEXTURE_2D_ARRAY, dummyShadowArray);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, 1, 1, 1, 0, GL_DEPTH_COMPONENT, GL_FLOAT, &depthOne);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

        const float depthFaces[6] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
        glGenTextures(1, &dummyPointShadowArray);
        glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, dummyPointShadowArray);
        glTexImage3D(GL_TEXTURE_CUBE_MAP_ARRAY, 0, GL_DEPTH_COMPONENT24, 1, 1, 6, 0, GL_DEPTH_COMPONENT, GL_FLOAT, depthFaces);
        glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, 0);

        const uint8_t zeroFaces[6 * 4] = {};
        glGenTextures(1, &dummyProbeArray);
        glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, dummyProbeArray);
        glTexImage3D(GL_TEXTURE_CUBE_MAP_ARRAY, 0, GL_RGBA8, 1, 1, 6, 0, GL_RGBA, GL_UNSIGNED_BYTE, zeroFaces);
        glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, 0);
    }

    std::shared_ptr<GPUMaterial> CompileLocalMaterial(const MaterialInstance& instance)
    {
        auto& resMgr = Renderer::GetResourceManager();
        auto mat = std::make_shared<GPUMaterial>();
        mat->revision = instance.GetRevision();
        mat->data = instance.ResolveMaterialData();

        auto resolveTex = [&](const Ref<TextureAsset>& texAsset, bool enabled, bool& outUses) -> GLuint {
            if (enabled && texAsset)
            {
                outUses = true;
                return resMgr.GetOrUploadTexture(texAsset).GetID();
            }
            outUses = false;
            return resMgr.GetWhiteTexture().GetID();
        };

        mat->albedoTexID = resolveTex(instance.GetAlbedoTexture(), instance.UsesAlbedoMap(), mat->usesAlbedoMap);
        mat->normalTexID = resolveTex(instance.GetNormalTexture(), instance.UsesNormalMap(), mat->usesNormalMap);
        mat->metallicTexID = resolveTex(instance.GetMetallicTexture(), instance.UsesMetallicMap(), mat->usesMetallicMap);
        mat->roughnessTexID = resolveTex(instance.GetRoughnessTex(), instance.UsesRoughnessMap(), mat->usesRoughnessMap);
        mat->aoTexID = resolveTex(instance.GetAOTexture(), instance.UsesAOMap(), mat->usesAOMap);
        mat->heightTexID = resolveTex(instance.GetHeightTexture(), instance.UsesHeightMap(), mat->usesHeightMap);
        mat->armTexID = resolveTex(instance.GetARMTexture(), instance.UsesARMMap(), mat->usesARMMap);
        mat->emissiveTexID = resolveTex(instance.GetEmissiveTexture(), instance.UsesEmissiveMap(), mat->usesEmissiveMap);
        mat->samplerID = instance.GetSampler().GetID();

        if (auto shaderAsset = instance.GetCustomShaderAsset())
        {
            mat->customShaderAsset = shaderAsset;
            mat->customShaderSet = resMgr.GetOrCompileShader(shaderAsset);
            for (const auto& uDef : shaderAsset->uniforms)
            {
                if (uDef.type != ShaderUniformType::Texture2D || uDef.engineTexture != EngineTextureType::None)
                    continue;
                AssetUUID texUUID = uDef.textureUUID;
                if (auto itU = mat->data.customUniforms.find(uDef.name); itU != mat->data.customUniforms.end())
                    texUUID = itU->second.textureUUID;

                GLuint texID = resMgr.GetWhiteTexture().GetID();
                if (texUUID.IsValid())
                {
                    if (auto texAsset = AssetManager::Get().GetAsset<TextureAsset>(texUUID))
                        texID = resMgr.GetOrUploadTexture(texAsset).GetID();
                }
                mat->customTextureIDs[uDef.name] = texID;
            }
        }

        mat->PackUBOData();
        return mat;
    }

    void SetupCameraAndStudioLights(const glm::vec3& targetCenter, const glm::vec3& camPos, float nearPlane, float farPlane, float sceneRadius)
    {
        const glm::vec3 forward = glm::normalize(targetCenter - camPos);
        const glm::vec3 worldUp(0.0f, 1.0f, 0.0f);
        const glm::vec3 right = glm::normalize(glm::cross(forward, worldUp));
        const glm::vec3 up = glm::normalize(glm::cross(right, forward));

        CameraUBOData camData{};
        camData.view = glm::lookAt(camPos, targetCenter, up);
        camData.projection = glm::perspective(glm::radians(kCameraFovDeg), 1.0f, nearPlane, farPlane);
        camData.invView = glm::inverse(camData.view);
        camData.invProjection = glm::inverse(camData.projection);
        camData.camPos = camPos;
        camData.windowSize = glm::vec2(static_cast<float>(PreviewSize), static_cast<float>(PreviewSize));
        camData.nearPlane = nearPlane;
        camData.farPlane = farPlane;
        cameraUBO->SetData(0, sizeof(CameraUBOData), &camData);

        LightUBOData lightData{};

        const glm::vec3 keyFromDir = glm::normalize(right * 0.58f + up * 0.72f - forward * 0.45f);
        lightData.hasDirLight = 1;
        lightData.dirLight.direction = glm::vec4(-keyFromDir, 0.0f); // w=0 disables shadows
        lightData.dirLight.colorIntensity = glm::vec4(1.0f, 0.98f, 0.94f, 2.5f);
        lightData.dirLight.cascadeCount = 1;

        const float lightDist = std::max(1.5f, sceneRadius * 3.0f);
        const float lightRange = std::max(10.0f, lightDist * 4.0f);

        const glm::vec3 fillPos = targetCenter + glm::normalize(-right * 0.85f + up * 0.25f - forward * 0.65f) * lightDist;
        const float fillDist2 = glm::dot(fillPos - targetCenter, fillPos - targetCenter);
        const float fillAttenComp = fillDist2 + 1.0f;

        const glm::vec3 rimPos = targetCenter + glm::normalize(-right * 0.50f + up * 0.70f + forward * 0.85f) * lightDist;
        const float rimDist2 = glm::dot(rimPos - targetCenter, rimPos - targetCenter);
        const float rimAttenComp = rimDist2 + 1.0f;

        lightData.pointLightCount = 2;

        lightData.pointLights[0].position = glm::vec4(fillPos, 1.0f);
        lightData.pointLights[0].colorIntensity = glm::vec4(0.80f, 0.88f, 1.0f, 0.85f * fillAttenComp);
        lightData.pointLights[0].radius = lightRange;
        lightData.pointLights[0].shadowIndex = -1;

        lightData.pointLights[1].position = glm::vec4(rimPos, 1.0f);
        lightData.pointLights[1].colorIntensity = glm::vec4(0.95f, 0.97f, 1.0f, 2.2f * rimAttenComp);
        lightData.pointLights[1].radius = lightRange;
        lightData.pointLights[1].shadowIndex = -1;

        lightData.spotLightCount = 0;
        lightUBO->SetData(0, sizeof(LightUBOData), &lightData);

        cameraUBO->Bind();
        lightUBO->Bind();
        probeUBO->Bind();
    }

    void BindGlobalPreviewUniforms(Shader& shader, bool isDefaultPBR)
    {
        shader.setInt("shadowMap", kDirShadowSlot);
        shader.setInt("pointShadowMap", kPointShadowSlot);
        shader.setInt("spotShadowMap", kSpotShadowSlot);
        shader.setInt("irradianceMap", kIrradianceSlot);
        shader.setInt("prefilterMap", kPrefilterSlot);
        shader.setInt("brdfLUT", kBrdfLutSlot);
        shader.setInt("ssaoTexture", kSsaoSlot);
        shader.setInt("contactShadowTexture", kContactShadowSlot);
        shader.setInt("reflectionProbeArray", kReflectionProbeSlot);

        shader.setBool("useIBL", true);
        shader.setFloat("iblIntensity", kStudioIblIntensity);
        shader.setVec3("ambientColor", glm::vec3(0.75f, 0.78f, 0.84f));
        shader.setFloat("ambientIntensity", kStudioAmbientIntensity);
        shader.setBool("useSSAO", false);
        shader.setBool("useContactShadows", false);
        shader.setInt("u_UseInstancing", 0);
        shader.setFloat("u_Time", 0.0f);

        if (isDefaultPBR)
        {
            shader.setInt("albedoMap", 0);
            shader.setInt("normalMap", 1);
            shader.setInt("metallicMap", 2);
            shader.setInt("roughnessMap", 3);
            shader.setInt("aoMap", 4);
            shader.setInt("heightMap", 5);
            shader.setInt("armMap", kArmSlot);
            shader.setInt("emissiveMap", kEmissiveSlot);
        }

        glBindTextureUnit(kDirShadowSlot, dummyShadowArray);
        glBindTextureUnit(kPointShadowSlot, dummyPointShadowArray);
        glBindTextureUnit(kSpotShadowSlot, dummyShadowArray);
        glBindTextureUnit(kIrradianceSlot, studioIrradianceMap);
        glBindTextureUnit(kPrefilterSlot, studioPrefilterMap);
        glBindTextureUnit(kBrdfLutSlot, brdfLutTex);
        glBindTextureUnit(kSsaoSlot, dummyBlack2D);
        glBindTextureUnit(kContactShadowSlot, dummyBlack2D);
        glBindTextureUnit(kReflectionProbeSlot, dummyProbeArray);
    }

    void BindMaterialForDraw(const GPUMaterial& mat, Shader*& activeShader, RenderStateCache& state, bool& globalsInitializedForShader)
    {
        Shader* customShader = nullptr;
        const ShaderAsset* customAsset = nullptr;
        if (mat.customShaderSet && mat.customShaderSet->IsValid() && mat.customShaderSet->staticShader)
        {
            customShader = mat.customShaderSet->staticShader.get();
            customAsset = mat.customShaderAsset.get();
        }

        Shader& defaultPBR = ShaderManager::Get("PBR");
        Shader* targetShader = customShader ? customShader : &defaultPBR;

        if (targetShader != activeShader)
        {
            targetShader->use();
            BindGlobalPreviewUniforms(*targetShader, customShader == nullptr);
            activeShader = targetShader;
            globalsInitializedForShader = true;
        }
        else if (!globalsInitializedForShader)
        {
            BindGlobalPreviewUniforms(*targetShader, customShader == nullptr);
            globalsInitializedForShader = true;
        }

        if (customShader && customAsset)
        {
            if (customAsset->isLit)
                customShader->setBool("receiveShadows", false);
            MaterialBinder::BindCustomUniforms(*customShader, mat, 18, 28, false);
        }
        else
        {
            mat.BindUBO();
            auto bindSlot = [&](uint32_t unit, bool used, GLuint texID) {
                if (used && texID != 0)
                {
                    state.BindTexture2D(unit, texID);
                    state.BindSampler(unit, mat.samplerID);
                }
                else
                {
                    state.BindSampler(unit, 0);
                    state.BindTexture2D(unit, 0);
                }
            };
            bindSlot(0, mat.usesAlbedoMap, mat.albedoTexID);
            bindSlot(1, mat.usesNormalMap, mat.normalTexID);
            bindSlot(2, mat.usesMetallicMap, mat.metallicTexID);
            bindSlot(3, mat.usesRoughnessMap, mat.roughnessTexID);
            bindSlot(4, mat.usesAOMap, mat.aoTexID);
            bindSlot(5, mat.usesHeightMap, mat.heightTexID);
            bindSlot(kArmSlot, mat.usesARMMap, mat.armTexID);
            bindSlot(kEmissiveSlot, mat.usesEmissiveMap, mat.emissiveTexID);
        }

        targetShader->setVec2("UVScale", mat.data.UVScale);
        targetShader->setVec2("UVOffset", mat.data.UVOffset);
    }

    void ApplyMaterialRenderModes(const GPUMaterial& mat, bool isTransparentPass, RenderStateCache& state)
    {
        const ShaderAsset* customAsset = (mat.customShaderSet && mat.customShaderSet->IsValid())
            ? mat.customShaderAsset.get()
            : nullptr;

        CullMode cull = (customAsset && customAsset->renderModes.hasCullMode)
            ? customAsset->renderModes.cullMode
            : mat.data.cullMode;
        state.SetCullMode(cull);

        state.SetDepthTest(!(customAsset && customAsset->renderModes.depthTestDisabled));
        state.SetWireframe(customAsset && customAsset->renderModes.wireframe);

        if (isTransparentPass)
        {
            state.SetDepthWrite(customAsset && customAsset->renderModes.depthDrawAlways);
            BlendMode blend = (customAsset && customAsset->renderModes.hasBlendMode)
                ? customAsset->renderModes.blendMode
                : mat.data.blendMode;
            if (blend == BlendMode::Mix)
            {
                state.SetBlend(false);
                glEnable(GL_BLEND);
                glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
                glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            }
            else
            {
                state.SetBlend(true, blend);
            }
        }
        else
        {
            state.SetDepthWrite(!(customAsset && customAsset->renderModes.depthDrawDisabled));
            const bool wantBlend = customAsset && customAsset->renderModes.hasBlendMode;
            state.SetBlend(wantBlend, wantBlend ? customAsset->renderModes.blendMode : BlendMode::Mix);
        }
    }

    bool IsMaterialTransparent(const GPUMaterial& mat)
    {
        if (mat.data.transparencyMode == TransparencyMode::Alpha)
            return true;
        if (mat.customShaderSet && mat.customShaderSet->IsValid() && mat.customShaderAsset)
        {
            if (mat.customShaderAsset->renderModes.hasBlendMode || mat.customShaderAsset->renderModes.depthDrawDisabled)
                return true;
        }
        return false;
    }

    void BeginHDRPass()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, msaaFBO);
        glViewport(0, 0, PreviewSize, PreviewSize);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDisable(GL_BLEND);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    }

    GLuint ResolveAndTonemap()
    {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msaaFBO);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFBO);
        glBlitFramebuffer(
            0, 0, PreviewSize, PreviewSize,
            0, 0, PreviewSize, PreviewSize,
            GL_COLOR_BUFFER_BIT, GL_NEAREST
        );

        GLuint outTex = 0;
        glGenTextures(1, &outTex);
        if (outTex == 0)
            return 0;

        glBindTexture(GL_TEXTURE_2D, outTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, PreviewSize, PreviewSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);

        glBindFramebuffer(GL_FRAMEBUFFER, ldrScratchFBO);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outTex, 0);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
            glDeleteTextures(1, &outTex);
            return 0;
        }

        glViewport(0, 0, PreviewSize, PreviewSize);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        tonemapShader.use();
        tonemapShader.setInt("u_HDRTexture", 0);
        tonemapShader.setFloat("u_Exposure", kPreviewExposure);
        glBindTextureUnit(0, resolveColorTex);
        glBindSampler(0, 0);

        glBindVertexArray(quadVAO);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glBindVertexArray(0);

        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
        return outTex;
    }

    GLuint RenderMaterialPreview(const std::filesystem::path& path)
    {
        if (!EnsureInitialized())
            return 0;

        const AssetUUID uuid = ResolveAssetUUID(path);
        if (!uuid.IsValid())
            return 0;

        Ref<MaterialAsset> matAsset = AssetManager::Get().GetAsset<MaterialAsset>(uuid);
        if (!matAsset)
            return 0;

        MaterialInstance instance = MaterialInstance::CreateFromAsset(matAsset);
        const uint64_t matKey = std::hash<AssetUUID>{}(uuid) & 0x7FFFFFFFFFFFFFFFULL;
        std::shared_ptr<GPUMaterial> gpuMat = Renderer::GetResourceManager().GetOrCompileMaterial(instance, matKey);
        if (!gpuMat)
            return 0;

        GLStateGuard guard;
        RenderStateCache state;
        state.Reset();

        BeginHDRPass();

        const glm::vec3 center(0.0f, 0.0f, 0.0f);
        const glm::vec3 camPos(0.0f, 0.15f, 3.65f);
        SetupCameraAndStudioLights(center, camPos, 0.1f, 50.0f, 1.0f);

        Shader* activeShader = nullptr;
        bool globalsInit = false;
        const bool isTransparent = IsMaterialTransparent(*gpuMat);

        BindMaterialForDraw(*gpuMat, activeShader, state, globalsInit);
        ApplyMaterialRenderModes(*gpuMat, isTransparent, state);

        activeShader->setMat4("model", glm::mat4(1.0f));
        activeShader->setMat3("normalMatrix", glm::mat3(1.0f));

        glBindVertexArray(sphereVAO);
        glDrawElements(GL_TRIANGLES, sphereIndexCount, GL_UNSIGNED_INT, 0);
        glBindVertexArray(0);

        for (uint32_t s = 0; s < 6; ++s)
            state.BindSampler(s, 0);
        state.BindSampler(kArmSlot, 0);
        state.BindSampler(kEmissiveSlot, 0);

        return ResolveAndTonemap();
    }

    GLuint RenderProp(const PropPreviewParams& params)
    {
        if (!params.sourceUUID.IsValid() || !EnsureInitialized())
            return 0;

        Scene tempScene("PrefabPreviewScene");
        if (params.isPrefab)
        {
            auto asset = AssetManager::Get().GetAsset<PrefabAsset>(params.sourceUUID);
            if (!asset || !asset->IsValid() || !PrefabUtility::Instantiate(tempScene, params.sourceUUID))
                return 0;
        }
        else
        {
            auto mesh = AssetManager::Get().GetAsset<MeshAsset>(params.sourceUUID);
            if (!mesh || !mesh->IsValid())
                return 0;
            auto entity = tempScene.CreateEntity("Preview Mesh");
            entity.AddComponent<MeshRendererComponent>(mesh);
        }

        const bool hasOverrides = params.materialOverrideUUID.IsValid() ||
            params.albedoOverrideUUID.IsValid() ||
            params.doubleSided ||
            params.useAlphaScissor ||
            params.tintColor != glm::vec4(1.0f);

        Ref<TextureAsset> overrideAlbedoTex;
        if (params.albedoOverrideUUID.IsValid())
            overrideAlbedoTex = AssetManager::Get().GetAsset<TextureAsset>(params.albedoOverrideUUID);

        auto applyOverrides = [&](MaterialInstance& inst) {
            if (overrideAlbedoTex && overrideAlbedoTex->IsValid())
                inst.SetAlbedoTexture(overrideAlbedoTex);
            if (params.doubleSided)
                inst.SetCullMode(CullMode::Disabled);
            if (params.useAlphaScissor)
            {
                inst.SetTransparencyMode(TransparencyMode::AlphaScissor);
                inst.SetAlphaCutoff(params.alphaCutoff);
            }
            if (params.doubleSided && !params.materialOverrideUUID.IsValid())
                inst.SetRoughness(0.88f);
            if (params.tintColor != glm::vec4(1.0f))
                inst.SetAlbedoColor(inst.GetAlbedoColor() * params.tintColor);
        };

        std::shared_ptr<GPUMaterial> overrideMat;
        if (params.materialOverrideUUID.IsValid() || (!params.isPrefab && hasOverrides))
        {
            MaterialInstance inst;
            if (params.materialOverrideUUID.IsValid())
            {
                if (auto matAsset = AssetManager::Get().GetAsset<MaterialAsset>(params.materialOverrideUUID))
                    inst = MaterialInstance::CreateFromAsset(matAsset);
            }
            applyOverrides(inst);
            overrideMat = CompileLocalMaterial(inst);
        }

        struct DrawItem
        {
            std::shared_ptr<GPUMesh> mesh;
            std::shared_ptr<GPUMaterial> material;
            glm::mat4 worldMatrix;
            glm::mat3 normalMatrix;
            unsigned int indexCount = 0;
            unsigned int indexOffset = 0;
            float distSq = 0.0f;
            bool transparent = false;
        };

        std::vector<DrawItem> items;
        AABB combinedAABB;

        auto& reg = tempScene.GetRegistry();
        auto& resMgr = Renderer::GetResourceManager();
        auto view = reg.view<TransformComponent, MeshRendererComponent>();

        for (auto entity : view)
        {
            if (reg.all_of<SceneTreeComponent>(entity) && !reg.get<SceneTreeComponent>(entity).isEffectiveActive)
                continue;

            const auto& mr = view.get<MeshRendererComponent>(entity);
            if (!mr.gpuMesh)
                continue;

            const unsigned int indexOffset = !mr.gpuMesh->lods.empty() ? mr.gpuMesh->lods[0].indexOffset : 0;
            const unsigned int drawCount = !mr.gpuMesh->lods.empty() ? mr.gpuMesh->lods[0].indexCount : mr.gpuMesh->indexCount;
            if (drawCount == 0)
                continue;

            const auto& tc = view.get<TransformComponent>(entity);
            const glm::mat4& worldMat = tc.GetWorldMatrix();

            std::shared_ptr<GPUMaterial> gpuMat = defaultMaterial;
            if (overrideMat)
            {
                gpuMat = overrideMat;
            }
            else if (hasOverrides)
            {
                MaterialInstance inst;
                if (reg.all_of<MaterialComponent>(entity))
                    inst = reg.get<MaterialComponent>(entity).GetInstance();
                applyOverrides(inst);
                gpuMat = CompileLocalMaterial(inst);
            }
            else if (reg.all_of<MaterialComponent>(entity))
            {
                const auto& mc = reg.get<MaterialComponent>(entity);
                if (!mc.GetInstance().HasAnyOverride())
                {
                    const AssetUUID matUuid = mc.GetMaterialUUID();
                    const uint64_t key = matUuid.IsValid() ? (std::hash<AssetUUID>{}(matUuid) & 0x7FFFFFFFFFFFFFFFULL) : 0ULL;
                    gpuMat = resMgr.GetOrCompileMaterial(mc.GetInstance(), key);
                }
                else
                {
                    gpuMat = CompileLocalMaterial(mc.GetInstance());
                }
            }
            if (!gpuMat)
                gpuMat = defaultMaterial;
            if (!gpuMat)
                continue;

            const AABB worldBox = mr.gpuMesh->localAABB.CalculateWorldAABB(worldMat);
            if (worldBox.IsValid())
            {
                combinedAABB.Expand(worldBox.min);
                combinedAABB.Expand(worldBox.max);
            }

            DrawItem item;
            item.mesh = mr.gpuMesh;
            item.material = std::move(gpuMat);
            item.worldMatrix = worldMat;
            item.normalMatrix = tc.GetNormalMatrix();
            item.indexCount = drawCount;
            item.indexOffset = indexOffset;
            item.transparent = IsMaterialTransparent(*item.material);
            items.push_back(std::move(item));
        }

        if (items.empty() || !combinedAABB.IsValid())
            return 0;

        const glm::vec3 center = combinedAABB.Center();
        const float radius = std::max(glm::length(combinedAABB.Size()) * 0.5f, 0.001f);

        const float yaw = glm::radians(38.0f);
        const float pitch = glm::radians(22.0f);
        const glm::vec3 viewDir = glm::normalize(glm::vec3(
            std::cos(pitch) * std::sin(yaw),
            std::sin(pitch),
            std::cos(pitch) * std::cos(yaw)
        ));

        const float halfFovRad = glm::radians(kCameraFovDeg * 0.5f);
        const float camDist = (radius / std::sin(halfFovRad)) * 1.12f;
        const glm::vec3 camPos = center + viewDir * camDist;
        const float nearPlane = std::max(0.01f, camDist - radius * 3.0f);
        const float farPlane = camDist + radius * 3.0f;

        std::vector<DrawItem*> opaqueItems;
        std::vector<DrawItem*> transparentItems;
        opaqueItems.reserve(items.size());

        for (auto& item : items)
        {
            const glm::vec3 pos(item.worldMatrix[3]);
            const glm::vec3 delta = pos - camPos;
            item.distSq = glm::dot(delta, delta);
            if (item.transparent)
                transparentItems.push_back(&item);
            else
                opaqueItems.push_back(&item);
        }

        std::sort(transparentItems.begin(), transparentItems.end(), [](const DrawItem* a, const DrawItem* b) {
            return a->distSq > b->distSq;
        });

        GLStateGuard guard;
        RenderStateCache state;
        state.Reset();

        BeginHDRPass();
        SetupCameraAndStudioLights(center, camPos, nearPlane, farPlane, radius);

        Shader* activeShader = nullptr;
        bool globalsInit = false;

        auto drawList = [&](const std::vector<DrawItem*>& list, bool transparentPass) {
            for (const DrawItem* item : list)
            {
                BindMaterialForDraw(*item->material, activeShader, state, globalsInit);
                ApplyMaterialRenderModes(*item->material, transparentPass, state);

                activeShader->setMat4("model", item->worldMatrix);
                activeShader->setMat3("normalMatrix", item->normalMatrix);

                item->mesh->Bind();
                glDrawElements(
                    GL_TRIANGLES,
                    item->indexCount,
                    GL_UNSIGNED_INT,
                    reinterpret_cast<const void*>(static_cast<uintptr_t>(item->indexOffset * sizeof(unsigned int)))
                );
            }
        };

        drawList(opaqueItems, false);
        drawList(transparentItems, true);

        glBindVertexArray(0);
        for (uint32_t s = 0; s < 6; ++s)
            state.BindSampler(s, 0);
        state.BindSampler(kArmSlot, 0);
        state.BindSampler(kEmissiveSlot, 0);

        return ResolveAndTonemap();
    }
};

PreviewRenderer& PreviewRenderer::Get()
{
    static PreviewRenderer instance;
    return instance;
}

PreviewRenderer::PreviewRenderer()
    : m_Impl(std::make_unique<Impl>())
{
}

PreviewRenderer::~PreviewRenderer()
{
    Shutdown();
}

GLuint PreviewRenderer::RenderMaterialPreview(const std::filesystem::path& path)
{
    return m_Impl->RenderMaterialPreview(path);
}

GLuint PreviewRenderer::RenderPrefabPreview(const std::filesystem::path& path)
{
    PropPreviewParams params;
    params.sourceUUID = ResolveAssetUUID(path);
    params.isPrefab = true;
    return m_Impl->RenderProp(params);
}

GLuint PreviewRenderer::GetPropPreview(const AssetUUID& uuid, bool prefab)
{
    PropPreviewParams params;
    params.sourceUUID = uuid;
    params.isPrefab = prefab;
    return GetPropPreview(params);
}

GLuint PreviewRenderer::GetPropPreview(const PropPreviewParams& params)
{
    if (m_Impl->propParams != params || m_Impl->propPreview == 0)
    {
        if (m_Impl->propPreview)
            glDeleteTextures(1, &m_Impl->propPreview);
        m_Impl->propPreview = 0;
        m_Impl->propPreview = m_Impl->RenderProp(params);
        m_Impl->propParams = params;
    }
    return m_Impl->propPreview;
}

void PreviewRenderer::Shutdown()
{
    if (m_Impl)
        m_Impl->Cleanup();
}

} // namespace rv
