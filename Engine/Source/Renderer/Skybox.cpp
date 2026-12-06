#include "rvelapch.h"
#include "Skybox.h"
#include <stb_image.h>
#include "Core/Log.h"
#include "Core/VFS.h"
#include "ShaderManager.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetRegistry.h"
#include "Asset/Types/TextureAsset.h"
#include "Renderer/TextureCache.h"
#include "Renderer/Texture.h"
#include <cmath>      

using namespace rv;

Skybox::Skybox()
    : skyboxVAO(0), skyboxVBO(0), skyboxTexture(0), irradianceMap(0), prefilterMap(0), brdfLUTTexture(0), prefilterMaxMipLevels(5)
{
}

Skybox::~Skybox()
{
    ClearHDR();
    ClearDynamicSky();

    if (skyboxVAO != 0) {
        glDeleteVertexArrays(1, &skyboxVAO);
        skyboxVAO = 0;
    }

    if (skyboxVBO != 0) {
        glDeleteBuffers(1, &skyboxVBO);
        skyboxVBO = 0;
    }

    if (quadVAO != 0) {
        glDeleteVertexArrays(1, &quadVAO);
        quadVAO = 0;
    }

    if (quadVBO != 0) {
        glDeleteBuffers(1, &quadVBO);
        quadVBO = 0;
    }
}

void Skybox::ClearDynamicSky()
{
    if (m_DynamicCubemap != 0) {
        glDeleteTextures(1, &m_DynamicCubemap);
        m_DynamicCubemap = 0;
    }
    if (m_DynamicIrradianceMap != 0) {
        glDeleteTextures(1, &m_DynamicIrradianceMap);
        m_DynamicIrradianceMap = 0;
    }
    if (m_DynamicPrefilterMap != 0) {
        glDeleteTextures(1, &m_DynamicPrefilterMap);
        m_DynamicPrefilterMap = 0;
    }
    if (m_DynamicCaptureFBO != 0) {
        glDeleteFramebuffers(1, &m_DynamicCaptureFBO);
        m_DynamicCaptureFBO = 0;
    }
    if (m_DynamicCaptureRBO != 0) {
        glDeleteRenderbuffers(1, &m_DynamicCaptureRBO);
        m_DynamicCaptureRBO = 0;
    }
    m_DynamicIBLDirty = true;
}

void Skybox::ClearHDR()
{
    if (skyboxTexture != 0) {
        glDeleteTextures(1, &skyboxTexture);
        skyboxTexture = 0;
    }

    if (irradianceMap != 0) {
        glDeleteTextures(1, &irradianceMap);
        irradianceMap = 0;
    }

    if (prefilterMap != 0) {
        glDeleteTextures(1, &prefilterMap);
        prefilterMap = 0;
    }

    if (brdfLUTTexture != 0) {
        glDeleteTextures(1, &brdfLUTTexture);
        brdfLUTTexture = 0;
    }

    m_HDRUUID = AssetUUID::Invalid();
    m_Path = Path();
}

void Skybox::Init(const std::vector<Path>& faces)
{
    this->skyboxTexture = loadCubemap(faces);
    setupSkybox();
}

void Skybox::InitHDR(const AssetUUID& uuid)
{
    if (!uuid.IsValid())
    {
        ClearHDR();
        return;
    }

    ClearHDR();

    Ref<TextureAsset> textureAsset = AssetManager::Get().GetAsset<TextureAsset>(uuid);
    auto fsPath = AssetManager::Get().GetRegistry().GetPath(uuid);

    GLuint hdrTexture = 0;
    bool shouldDeleteHDRTexture = false;

    if (textureAsset)
    {
        Texture& tex = TextureCache::Get().GetOrCreate(textureAsset);
        hdrTexture = tex.GetID();
        m_HDRUUID = uuid;
        if (!fsPath.empty())
        {
            m_Path = Path::FromAbsolute(fsPath.string());
        }
    }
    else
    {
        // fallback
        if (!fsPath.empty())
        {
            Path p = Path::FromAbsolute(fsPath.string());
            hdrTexture = LoadHDRTexture(p);
            shouldDeleteHDRTexture = true;
            m_HDRUUID = uuid;
            m_Path = p;
        }
        else
        {
            LOG_ERROR("Skybox::InitHDR: Failed to find asset with UUID: {}", uuid.ToString());
            return;
        }
    }

    if (hdrTexture == 0)
    {
        LOG_ERROR("Skybox::InitHDR: Failed to get HDR texture for UUID: {}", uuid.ToString());
        return;
    }

    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    setupSkybox();
    SetupQuad();

    skyboxTexture = ConvertEquirectangularToCubemap(hdrTexture);
    GenerateIBLMaps();

    if (shouldDeleteHDRTexture)
    {
        glDeleteTextures(1, &hdrTexture);
    }
}

void Skybox::InitHDR(const Path& hdrFilePath)
{
    if (!hdrFilePath.IsValid())
    {
        ClearHDR();
        return;
    }

    AssetUUID uuid = AssetManager::Get().GetRegistry().GetUUID(hdrFilePath.GetAbsolute());
    if (!uuid.IsValid())
    {
        uuid = AssetManager::Get().GetRegistry().GetUUID(hdrFilePath.GetVirtual());
    }
    if (!uuid.IsValid())
    {
        auto metaPath = AssetMeta::GetMetaPath(hdrFilePath.GetAbsolute());
        if (std::filesystem::exists(metaPath))
        {
            AssetMeta meta;
            if (meta.LoadFromFile(metaPath) && meta.uuid.IsValid())
            {
                uuid = meta.uuid;
            }
        }
    }

    if (uuid.IsValid())
    {
        InitHDR(uuid);
        return;
    }

    ClearHDR();
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    GLuint hdrTexture = LoadHDRTexture(hdrFilePath);
    if (hdrTexture == 0)
        return;

    m_Path = hdrFilePath;
    m_HDRUUID = AssetUUID::Invalid();
    setupSkybox();
    SetupQuad();

    skyboxTexture = ConvertEquirectangularToCubemap(hdrTexture);
    GenerateIBLMaps();
    glDeleteTextures(1, &hdrTexture);
}

void Skybox::GenerateIBLMaps()
{
    GenerateIrradianceMap();
    GeneratePrefilterMap();
    GenerateBRDFLUT();
}

void Skybox::Render(const glm::mat4& projection, const glm::mat4& view, GLuint screenFBO)
{
    if (skyboxTexture == 0)
        return;

    Shader& shader = ShaderManager::Get("Skybox");

    glBindFramebuffer(GL_FRAMEBUFFER, screenFBO);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);

    shader.use();
    shader.setMat4("u_Projection", projection);
    shader.setMat4("u_View", view);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, skyboxTexture);
    shader.setInt("skybox", 0);

    glBindVertexArray(skyboxVAO);
    glDrawArrays(GL_TRIANGLES, 0, 36);
    glBindVertexArray(0);

    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
}


GLuint Skybox::ConvertEquirectangularToCubemap(GLuint hdrTexture)
{
    const unsigned int captureSize = 512;
    glDisable(GL_CULL_FACE);

    GLuint envCubemap;
    glGenTextures(1, &envCubemap);
    glBindTexture(GL_TEXTURE_CUBE_MAP, envCubemap);
    for (unsigned int i = 0; i < 6; ++i)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, captureSize, captureSize, 0, GL_RGB, GL_FLOAT, nullptr);

    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    GLuint captureFBO, captureRBO;
    glGenFramebuffers(1, &captureFBO);
    glGenRenderbuffers(1, &captureRBO);

    glBindFramebuffer(GL_FRAMEBUFFER, captureFBO);
    glBindRenderbuffer(GL_RENDERBUFFER, captureRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, captureSize, captureSize);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, captureRBO);

    glm::mat4 captureProjection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
    glm::mat4 captureViews[] =
    {
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(1, 0, 0), glm::vec3(0, -1, 0)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(-1, 0, 0), glm::vec3(0, -1, 0)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(0, 1, 0), glm::vec3(0, 0, 1)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(0, -1, 0), glm::vec3(0, 0, -1)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(0, 0, -1), glm::vec3(0, -1, 0))
    };

    Shader& shader = ShaderManager::Get("ToCubemap");
    shader.use();
    shader.setInt("equirectangularMap", 0);
    shader.setMat4("projection", captureProjection);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdrTexture);

    glViewport(0, 0, captureSize, captureSize);
    glBindFramebuffer(GL_FRAMEBUFFER, captureFBO);
    for (unsigned int i = 0; i < 6; ++i)
    {
        shader.setMat4("view", captureViews[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
            GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, envCubemap, 0);

        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glBindVertexArray(skyboxVAO);
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    glBindTexture(GL_TEXTURE_CUBE_MAP, envCubemap);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    glDeleteFramebuffers(1, &captureFBO);
    glDeleteRenderbuffers(1, &captureRBO);
    glEnable(GL_CULL_FACE);

    return envCubemap;
}

GLuint Skybox::LoadHDRTexture(const Path& hdrPath)
{
    stbi_set_flip_vertically_on_load(true);
    int width = 0, height = 0, nrComponents = 0;
    float* data = nullptr;

    if (VFS::Get().IsMounted())
    {
        std::vector<uint8_t> buffer;
        std::string relPath = hdrPath.GetVirtualStr();
        if (!VFS::Get().ReadFile(relPath, buffer))
        {
            if (relPath.rfind("Assets/", 0) != 0)
                VFS::Get().ReadFile("Assets/" + relPath, buffer);
        }

        if (!buffer.empty())
        {
            data = stbi_loadf_from_memory(buffer.data(), static_cast<int>(buffer.size()), &width, &height, &nrComponents, 0);
        }
    }

    if (!data)
    {
        data = stbi_loadf(hdrPath.GetAbsoluteStr().c_str(), &width, &height, &nrComponents, 0);
    }
    stbi_set_flip_vertically_on_load(false);
    if (!data)
    {
        LOG_ERROR("Failed to load HDR texture at path: {}", hdrPath.GetAbsoluteStr());
        return 0;
    }
    GLuint textureID;
    glGenTextures(1, &textureID);
    glBindTexture(GL_TEXTURE_2D, textureID);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, width, height, 0, GL_RGB, GL_FLOAT, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    stbi_image_free(data);
    return textureID;
}

GLuint Skybox::loadCubemap(const std::vector<Path>& faces)
{
    GLuint textureID;
    glGenTextures(1, &textureID);
    glBindTexture(GL_TEXTURE_CUBE_MAP, textureID);

    int width, height, nrChannels;
    for (GLuint i = 0; i < faces.size(); i++)
    {
        unsigned char* data = stbi_load(faces[i].GetAbsoluteStr().c_str(), &width, &height, &nrChannels, 0);
        if (data)
        {
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, data);
            stbi_image_free(data);
        }
        else
        {
            LOG_WARN("Cubemap texture failed to load at path: {}", faces[i].GetAbsoluteStr().c_str());
            stbi_image_free(data);
        }
    }

    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    return textureID;
}

void Skybox::setupSkybox()
{
    GLfloat skyboxVertices[] = {
        -1.0f, -1.0f, -1.0f,  1.0f, -1.0f, -1.0f, -1.0f,  1.0f, -1.0f,
            1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,  1.0f, -1.0f,
            -1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f, -1.0f,  1.0f,
            1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,
            -1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f, -1.0f,  1.0f, -1.0f,
            -1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f,
            1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f,
            1.0f, -1.0f,  1.0f,  1.0f,  1.0f, -1.0f,  1.0f,  1.0f,  1.0f,
            -1.0f,  1.0f, -1.0f, -1.0f,  1.0f,  1.0f,  1.0f,  1.0f, -1.0f,
            1.0f,  1.0f, -1.0f, -1.0f,  1.0f,  1.0f,  1.0f,  1.0f,  1.0f,
            -1.0f, -1.0f, -1.0f,  1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f,
            1.0f, -1.0f, -1.0f,  1.0f, -1.0f,  1.0f, -1.0f, -1.0f,  1.0f
    };

    glGenVertexArrays(1, &skyboxVAO);
    glGenBuffers(1, &skyboxVBO);

    glBindVertexArray(skyboxVAO);
    glBindBuffer(GL_ARRAY_BUFFER, skyboxVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(skyboxVertices), &skyboxVertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);
}

void Skybox::GenerateIrradianceMap()
{
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glGenTextures(1, &irradianceMap);
    glBindTexture(GL_TEXTURE_CUBE_MAP, irradianceMap);
    for (unsigned int i = 0; i < 6; ++i)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, IRRADIANCE_SIZE, IRRADIANCE_SIZE, 0, GL_RGB, GL_FLOAT, nullptr);

    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    GLuint captureFBO, captureRBO;
    SetupCaptureFBO(captureFBO, captureRBO, IRRADIANCE_SIZE);

    glm::mat4 captureProjection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
    glm::mat4 captureViews[] =
    {
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(1, 0, 0), glm::vec3(0, -1, 0)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(-1, 0, 0), glm::vec3(0, -1, 0)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(0, 1, 0), glm::vec3(0, 0, 1)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(0, -1, 0), glm::vec3(0, 0, -1)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(0, 0, -1), glm::vec3(0, -1, 0))
    };

    Shader& irradianceShader = ShaderManager::Get("Irradiance");
    irradianceShader.use();
    irradianceShader.setInt("environmentMap", 0);
    irradianceShader.setMat4("projection", captureProjection);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, skyboxTexture);

    glViewport(0, 0, IRRADIANCE_SIZE, IRRADIANCE_SIZE);
    glBindFramebuffer(GL_FRAMEBUFFER, captureFBO);
    for (unsigned int i = 0; i < 6; ++i)
    {
        irradianceShader.setMat4("view", captureViews[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, irradianceMap, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glBindVertexArray(skyboxVAO);
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &captureFBO);
    glDeleteRenderbuffers(1, &captureRBO);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);

}



void Skybox::GeneratePrefilterMap()
{
    glDisable(GL_CULL_FACE);

    prefilterMaxMipLevels = 8;
    glGenTextures(1, &prefilterMap);
    glBindTexture(GL_TEXTURE_CUBE_MAP, prefilterMap);

    glTexStorage2D(GL_TEXTURE_CUBE_MAP, prefilterMaxMipLevels, GL_RGB16F, PREFILTER_SIZE, PREFILTER_SIZE);

    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    GLuint captureFBO, captureRBO;
    glGenFramebuffers(1, &captureFBO);
    glGenRenderbuffers(1, &captureRBO);

    glm::mat4 captureProjection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
    glm::mat4 captureViews[] =
    {
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(1, 0, 0), glm::vec3(0, -1, 0)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(-1, 0, 0), glm::vec3(0, -1, 0)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(0, 1, 0), glm::vec3(0, 0, 1)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(0, -1, 0), glm::vec3(0, 0, -1)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0)),
        glm::lookAt(glm::vec3(0,0,0), glm::vec3(0, 0, -1), glm::vec3(0, -1, 0))
    };


    Shader& prefilterShader = ShaderManager::Get("Prefilter");
    prefilterShader.use();
    prefilterShader.setInt("environmentMap", 0);
    prefilterShader.setMat4("projection", captureProjection);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, skyboxTexture);

    for (unsigned int mip = 0; mip < prefilterMaxMipLevels; ++mip)
    {
        unsigned int mipWidth = static_cast<unsigned int>(PREFILTER_SIZE * std::pow(0.5, mip));
        unsigned int mipHeight = static_cast<unsigned int>(PREFILTER_SIZE * std::pow(0.5, mip));

        glBindFramebuffer(GL_FRAMEBUFFER, captureFBO);
        glBindRenderbuffer(GL_RENDERBUFFER, captureRBO);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, mipWidth, mipHeight);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, captureRBO);

        float roughness = (float)mip / (float)(prefilterMaxMipLevels - 1);
        prefilterShader.setFloat("roughness", roughness);

        glViewport(0, 0, mipWidth, mipHeight);

        for (unsigned int i = 0; i < 6; ++i)
        {
            prefilterShader.setMat4("view", captureViews[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, prefilterMap, mip);

            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
                LOG_ERROR("Prefilter FBO incomplete at mip {} face {}", mip, i);
            }

            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            glBindVertexArray(skyboxVAO);
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &captureFBO);
    glDeleteRenderbuffers(1, &captureRBO);

    glEnable(GL_CULL_FACE);
}

void Skybox::GenerateBRDFLUT()
{
    glGenTextures(1, &brdfLUTTexture);
    glBindTexture(GL_TEXTURE_2D, brdfLUTTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, BRDF_LUT_SIZE, BRDF_LUT_SIZE, 0, GL_RG, GL_FLOAT, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    GLuint captureFBO, captureRBO;
    glGenFramebuffers(1, &captureFBO);
    glGenRenderbuffers(1, &captureRBO);

    glBindFramebuffer(GL_FRAMEBUFFER, captureFBO);
    glBindRenderbuffer(GL_RENDERBUFFER, captureRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, BRDF_LUT_SIZE, BRDF_LUT_SIZE);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, captureRBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, brdfLUTTexture, 0);

    glViewport(0, 0, BRDF_LUT_SIZE, BRDF_LUT_SIZE);
    Shader& brdfShader = ShaderManager::Get("BRDF");
    brdfShader.use();
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glBindVertexArray(quadVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &captureFBO);
    glDeleteRenderbuffers(1, &captureRBO);
}

void Skybox::SetupCaptureFBO(GLuint& captureFBO, GLuint& captureRBO, int size)
{
    glGenFramebuffers(1, &captureFBO);
    glGenRenderbuffers(1, &captureRBO);

    glBindFramebuffer(GL_FRAMEBUFFER, captureFBO);
    glBindRenderbuffer(GL_RENDERBUFFER, captureRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, size, size);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, captureRBO);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    {
        LOG_ERROR("Capture FBO incomplete");
    }
}

void Skybox::BindDynamicSkyUniforms(Shader& shader, const DynamicSkySettings& settings,
                                    const DynamicSkyState& state, bool isIBLCapture)
{
    shader.setVec3("u_SunDir", state.sunDirection);
    shader.setVec3("u_MoonDir", state.moonDirection);
    shader.setFloat("u_MoonPhase", settings.moonPhase);
    shader.setFloat("u_StarRotation", state.starRotation);
    shader.setFloat("u_ElapsedTime", state.elapsedTime);

    shader.setFloat("u_RayleighStrength", settings.rayleighStrength);
    shader.setFloat("u_MieStrength", settings.mieStrength);
    shader.setFloat("u_MieAnisotropy", settings.mieAnisotropy);
    shader.setFloat("u_Turbidity", settings.turbidity);
    shader.setFloat("u_AtmosphereExposure", settings.atmosphereExposure);
    shader.setVec3("u_SkyTint", settings.skyTint);
    shader.setVec3("u_HorizonTint", settings.horizonTint);
    shader.setVec3("u_GroundColor", settings.groundColor);
    shader.setVec3("u_NightTint", settings.nightTint);

    shader.setFloat("u_SunDiskSize", settings.sunDiskSize);
    shader.setFloat("u_SunIntensity", settings.sunIntensity);
    shader.setVec3("u_SunColor", settings.sunColor);
    shader.setFloat("u_MoonDiskSize", settings.moonDiskSize);
    shader.setFloat("u_MoonIntensity", settings.moonIntensity);
    shader.setVec3("u_MoonColor", settings.moonColor);
    shader.setFloat("u_MoonEarthshine", settings.moonEarthshine);

    shader.setFloat("u_StarIntensity", settings.starIntensity);
    shader.setFloat("u_StarTwinkleSpeed", settings.starTwinkleSpeed);
    shader.setFloat("u_MilkyWayIntensity", settings.milkyWayIntensity);

    int activeCloudMode = (settings.cloudMode == CloudMode::Procedural2D) ? 1 : 0;
    shader.setInt("u_CloudMode", activeCloudMode);
    shader.setFloat("u_CumulusCoverage", settings.cumulusCoverage);
    shader.setFloat("u_CumulusDensity", settings.cumulusDensity);
    shader.setFloat("u_CumulusScale", settings.cumulusScale);
    shader.setFloat("u_CumulusSpeed", settings.cumulusSpeed);
    shader.setFloat("u_CirrusCoverage", settings.cirrusCoverage);
    shader.setFloat("u_CirrusScale", settings.cirrusScale);
    shader.setFloat("u_CirrusSpeed", settings.cirrusSpeed);
    shader.setVec2("u_WindDir", settings.windDirection);
    shader.setFloat("u_CloudScattering", settings.cloudScattering);

    shader.setInt("u_IsIBLCapture", isIBLCapture ? 1 : 0);
}

void Skybox::EnsureDynamicSkyResources()
{
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

    if (skyboxVAO == 0)
        setupSkybox();
    if (quadVAO == 0)
        SetupQuad();
    if (brdfLUTTexture == 0)
        GenerateBRDFLUT();

    if (m_DynamicCubemap == 0)
    {
        glGenTextures(1, &m_DynamicCubemap);
        glBindTexture(GL_TEXTURE_CUBE_MAP, m_DynamicCubemap);
        for (unsigned int i = 0; i < 6; ++i)
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, DYNAMIC_CUBEMAP_SIZE, DYNAMIC_CUBEMAP_SIZE, 0, GL_RGB, GL_FLOAT, nullptr);

        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }

    if (m_DynamicIrradianceMap == 0)
    {
        glGenTextures(1, &m_DynamicIrradianceMap);
        glBindTexture(GL_TEXTURE_CUBE_MAP, m_DynamicIrradianceMap);
        for (unsigned int i = 0; i < 6; ++i)
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, IRRADIANCE_SIZE, IRRADIANCE_SIZE, 0, GL_RGB, GL_FLOAT, nullptr);

        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }

    if (m_DynamicPrefilterMap == 0)
    {
        prefilterMaxMipLevels = 8;
        glGenTextures(1, &m_DynamicPrefilterMap);
        glBindTexture(GL_TEXTURE_CUBE_MAP, m_DynamicPrefilterMap);
        glTexStorage2D(GL_TEXTURE_CUBE_MAP, prefilterMaxMipLevels, GL_RGB16F, PREFILTER_SIZE, PREFILTER_SIZE);

        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }

    if (m_DynamicCaptureFBO == 0)
    {
        glGenFramebuffers(1, &m_DynamicCaptureFBO);
        glGenRenderbuffers(1, &m_DynamicCaptureRBO);
    }
}

void Skybox::RenderDynamicSky(const glm::mat4& projection, const glm::mat4& view, GLuint screenFBO,
                              const DynamicSkySettings& settings, const DynamicSkyState& state)
{
    if (skyboxVAO == 0)
        setupSkybox();

    Shader& shader = ShaderManager::Get("DynamicSky");

    glBindFramebuffer(GL_FRAMEBUFFER, screenFBO);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);

    shader.use();
    shader.setMat4("u_Projection", projection);
    shader.setMat4("u_View", view);
    BindDynamicSkyUniforms(shader, settings, state, false);

    glBindVertexArray(skyboxVAO);
    glDrawArrays(GL_TRIANGLES, 0, 36);
    glBindVertexArray(0);

    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
}

void Skybox::UpdateDynamicSkyIBL(const DynamicSkySettings& settings, const DynamicSkyState& state,
                                 float dt, bool forceUpdate)
{
    m_IBLUpdateTimer += dt;

    bool needUpdate = forceUpdate || (m_DynamicCubemap == 0);
    if (!needUpdate && m_IBLUpdateTimer >= settings.iblMinUpdateInterval)
    {
        if (m_DynamicIBLDirty)
        {
            needUpdate = true;
        }
        else
        {
            float sunCosThreshold = std::cos(glm::radians(settings.iblUpdateAngleThresholdDeg));
            float sunDot = glm::dot(glm::normalize(state.sunDirection), glm::normalize(m_LastIBLSunDir));
            float moonDot = glm::dot(glm::normalize(state.moonDirection), glm::normalize(m_LastIBLMoonDir));
            if (sunDot < sunCosThreshold || moonDot < sunCosThreshold)
                needUpdate = true;
        }
    }

    if (!needUpdate)
        return;

    GLint prevViewport[4];
    glGetIntegerv(GL_VIEWPORT, prevViewport);

    EnsureDynamicSkyResources();

    const glm::mat4 captureProjection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
    const glm::mat4 captureViews[] =
    {
        glm::lookAt(glm::vec3(0.0f), glm::vec3( 1.0f,  0.0f,  0.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3(-1.0f,  0.0f,  0.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3( 0.0f,  1.0f,  0.0f), glm::vec3(0.0f,  0.0f,  1.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3( 0.0f, -1.0f,  0.0f), glm::vec3(0.0f,  0.0f, -1.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3( 0.0f,  0.0f,  1.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
        glm::lookAt(glm::vec3(0.0f), glm::vec3( 0.0f,  0.0f, -1.0f), glm::vec3(0.0f, -1.0f,  0.0f))
    };

    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);

    // Capture DynamicSky
    glBindFramebuffer(GL_FRAMEBUFFER, m_DynamicCaptureFBO);
    glBindRenderbuffer(GL_RENDERBUFFER, m_DynamicCaptureRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, DYNAMIC_CUBEMAP_SIZE, DYNAMIC_CUBEMAP_SIZE);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_DynamicCaptureRBO);
    glViewport(0, 0, DYNAMIC_CUBEMAP_SIZE, DYNAMIC_CUBEMAP_SIZE);

    Shader& skyShader = ShaderManager::Get("DynamicSky");
    skyShader.use();
    skyShader.setMat4("u_Projection", captureProjection);
    BindDynamicSkyUniforms(skyShader, settings, state, true);

    glBindVertexArray(skyboxVAO);
    for (unsigned int i = 0; i < 6; ++i)
    {
        skyShader.setMat4("u_View", captureViews[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, m_DynamicCubemap, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // Generate irradiance map
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, IRRADIANCE_SIZE, IRRADIANCE_SIZE);
    glViewport(0, 0, IRRADIANCE_SIZE, IRRADIANCE_SIZE);

    Shader& irradianceShader = ShaderManager::Get("Irradiance");
    irradianceShader.use();
    irradianceShader.setInt("environmentMap", 0);
    irradianceShader.setMat4("projection", captureProjection);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_DynamicCubemap);

    for (unsigned int i = 0; i < 6; ++i)
    {
        irradianceShader.setMat4("view", captureViews[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, m_DynamicIrradianceMap, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // Generate Prefilter map
    Shader& prefilterShader = ShaderManager::Get("Prefilter");
    prefilterShader.use();
    prefilterShader.setInt("environmentMap", 0);
    prefilterShader.setMat4("projection", captureProjection);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_DynamicCubemap);

    for (int mip = 0; mip < prefilterMaxMipLevels; ++mip)
    {
        unsigned int mipWidth = static_cast<unsigned int>(PREFILTER_SIZE * std::pow(0.5, mip));
        unsigned int mipHeight = static_cast<unsigned int>(PREFILTER_SIZE * std::pow(0.5, mip));

        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, mipWidth, mipHeight);
        glViewport(0, 0, mipWidth, mipHeight);

        float roughness = static_cast<float>(mip) / static_cast<float>(prefilterMaxMipLevels - 1);
        prefilterShader.setFloat("roughness", roughness);

        for (unsigned int i = 0; i < 6; ++i)
        {
            prefilterShader.setMat4("view", captureViews[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, m_DynamicPrefilterMap, mip);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }

    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);

    m_DynamicIBLDirty = false;
    m_LastIBLSunDir = state.sunDirection;
    m_LastIBLMoonDir = state.moonDirection;
    m_IBLUpdateTimer = 0.0f;
}

void Skybox::SetupQuad()
{
    float quadVertices[] = {
        -1.0f, -1.0f, 0.0f, 0.0f, 0.0f,
            1.0f, -1.0f, 0.0f, 1.0f, 0.0f,
        -1.0f,  1.0f, 0.0f, 0.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 0.0f, 1.0f,
            1.0f, -1.0f, 0.0f, 1.0f, 0.0f,
            1.0f,  1.0f, 0.0f, 1.0f, 1.0f
    };
    glGenVertexArrays(1, &quadVAO);
    glGenBuffers(1, &quadVBO);
    glBindVertexArray(quadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);
}