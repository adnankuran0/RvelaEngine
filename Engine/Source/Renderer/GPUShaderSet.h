#pragma once
#include "Core/Ref.h"
#include "Asset/Types/ShaderAsset.h"
#include "Renderer/Shader.h"
#include "Renderer/Sampler.h"
#include "Renderer/CustomShaderGenerator.h"
#include "Core/Log.h"
#include "Core/Path.h"
#include <string>
#include <unordered_map>

namespace rv {

struct GPUShaderSet
{
    uint64_t compiledVersion = 0;
    bool compileSuccess = false;
    std::string compileError;

    Ref<Shader> staticShader;
    Ref<Shader> skeletalShader;
    Ref<Shader> directionalShadowShader;
    Ref<Shader> skeletalDirectionalShadowShader;
    Ref<Shader> pointShadowShader;
    Ref<Shader> skeletalPointShadowShader;
    Ref<Shader> gBufferShader;
    Ref<Shader> skeletalGBufferShader;
    Ref<Shader> entityBufferShader;
    Ref<Shader> skeletalEntityBufferShader;
    Ref<Shader> grassShader;
    Ref<Shader> grassGBufferShader;
    Ref<Shader> grassDirectionalShadowShader;

    std::unordered_map<std::string, Ref<Sampler>> samplers;

    bool IsValid() const noexcept { return compileSuccess && static_cast<bool>(staticShader); }

    bool CompileFromAsset(ShaderAsset& asset)
    {
        compiledVersion = asset.GetVersion();
        std::string glslSource;
        std::string genError;
        if (!CustomShaderGenerator::GenerateGLSL(asset.source, asset.isLit, asset.renderModes, asset.uniforms, glslSource, genError))
        {
            compileSuccess = false;
            compileError = genError;
            asset.compileSuccess = false;
            asset.compileError = genError;
            LOG_ERROR("Shader generation failed: {}", compileError);
            return false;
        }

        staticShader = CreateRef<Shader>();
        if (!staticShader->InitFromSource("CustomShader_" + asset.GetUUID().ToString(), glslSource, {}, ENGINE_PATH("Shaders\\pbr.glsl")))
        {
            compileSuccess = false;
            compileError = staticShader->GetLastCompileLog();
            asset.compileSuccess = false;
            asset.compileError = compileError;
            LOG_ERROR("Static shader compile failed for {}: {}", asset.GetUUID().ToString(), compileError);
            return false;
        }

        skeletalShader = CreateRef<Shader>();
        if (!skeletalShader->InitFromSource("CustomShader_Skeletal_" + asset.GetUUID().ToString(), glslSource, { "SKELETAL" }, ENGINE_PATH("Shaders\\pbr.glsl")))
        {
            compileSuccess = false;
            compileError = skeletalShader->GetLastCompileLog();
            asset.compileSuccess = false;
            asset.compileError = compileError;
            LOG_ERROR("Skeletal shader compile failed for {}: {}", asset.GetUUID().ToString(), compileError);
            return false;
        }

        grassShader = CreateRef<Shader>();
        if (!grassShader->InitFromSource("CustomShader_Grass_" + asset.GetUUID().ToString(), glslSource, { "GRASS_INSTANCED" }, ENGINE_PATH("Shaders\\pbr.glsl")))
        {
            LOG_WARN("Custom grass shader compile failed for {}: {}", asset.GetUUID().ToString(), grassShader->GetLastCompileLog());
            grassShader.Reset();
        }

        directionalShadowShader.Reset();
        skeletalDirectionalShadowShader.Reset();
        grassDirectionalShadowShader.Reset();
        pointShadowShader.Reset();
        skeletalPointShadowShader.Reset();

        std::string dirShadowGLSL, pointShadowGLSL, shadowError;
        if (CustomShaderGenerator::GenerateShadowGLSL(asset.source, dirShadowGLSL, pointShadowGLSL, shadowError))
        {
            directionalShadowShader = CreateRef<Shader>();
            if (!directionalShadowShader->InitFromSource("CustomShader_Shadow_" + asset.GetUUID().ToString(), dirShadowGLSL, {}, ENGINE_PATH("Shaders\\directionalShadow.glsl")))
            {
                directionalShadowShader.Reset();
            }

            skeletalDirectionalShadowShader = CreateRef<Shader>();
            if (!skeletalDirectionalShadowShader->InitFromSource("CustomShader_Skeletal_Shadow_" + asset.GetUUID().ToString(), dirShadowGLSL, { "SKELETAL" }, ENGINE_PATH("Shaders\\directionalShadow.glsl")))
            {
                skeletalDirectionalShadowShader.Reset();
            }

            grassDirectionalShadowShader = CreateRef<Shader>();
            if (!grassDirectionalShadowShader->InitFromSource("CustomShader_Grass_Shadow_" + asset.GetUUID().ToString(), dirShadowGLSL, { "GRASS_INSTANCED" }, ENGINE_PATH("Shaders\\directionalShadow.glsl")))
            {
                grassDirectionalShadowShader.Reset();
            }

            pointShadowShader = CreateRef<Shader>();
            if (!pointShadowShader->InitFromSource("CustomShader_PointShadow_" + asset.GetUUID().ToString(), pointShadowGLSL, {}, ENGINE_PATH("Shaders\\pointShadow.glsl")))
            {
                pointShadowShader.Reset();
            }

            skeletalPointShadowShader = CreateRef<Shader>();
            if (!skeletalPointShadowShader->InitFromSource("CustomShader_Skeletal_PointShadow_" + asset.GetUUID().ToString(), pointShadowGLSL, { "SKELETAL" }, ENGINE_PATH("Shaders\\pointShadow.glsl")))
            {
                skeletalPointShadowShader.Reset();
            }
        }

        gBufferShader.Reset();
        skeletalGBufferShader.Reset();
        grassGBufferShader.Reset();
        entityBufferShader.Reset();
        skeletalEntityBufferShader.Reset();

        std::string gBufferGLSL, entityBufferGLSL, gBufferError;
        if (CustomShaderGenerator::GenerateGBufferGLSL(asset.source, gBufferGLSL, entityBufferGLSL, gBufferError))
        {
            gBufferShader = CreateRef<Shader>();
            if (!gBufferShader->InitFromSource("CustomShader_GBuffer_" + asset.GetUUID().ToString(), gBufferGLSL, {}, ENGINE_PATH("Shaders\\geometry.glsl")))
                gBufferShader.Reset();

            skeletalGBufferShader = CreateRef<Shader>();
            if (!skeletalGBufferShader->InitFromSource("CustomShader_Skeletal_GBuffer_" + asset.GetUUID().ToString(), gBufferGLSL, { "SKELETAL" }, ENGINE_PATH("Shaders\\geometry.glsl")))
                skeletalGBufferShader.Reset();

            grassGBufferShader = CreateRef<Shader>();
            if (!grassGBufferShader->InitFromSource("CustomShader_Grass_GBuffer_" + asset.GetUUID().ToString(), gBufferGLSL, { "GRASS_INSTANCED" }, ENGINE_PATH("Shaders\\geometry.glsl")))
                grassGBufferShader.Reset();

            entityBufferShader = CreateRef<Shader>();
            if (!entityBufferShader->InitFromSource("CustomShader_EntityBuffer_" + asset.GetUUID().ToString(), entityBufferGLSL, {}, ENGINE_PATH("Shaders\\entityBuffer.glsl")))
                entityBufferShader.Reset();

            skeletalEntityBufferShader = CreateRef<Shader>();
            if (!skeletalEntityBufferShader->InitFromSource("CustomShader_Skeletal_EntityBuffer_" + asset.GetUUID().ToString(), entityBufferGLSL, { "SKELETAL" }, ENGINE_PATH("Shaders\\entityBuffer.glsl")))
                skeletalEntityBufferShader.Reset();
        }

        samplers.clear();
        for (const auto& u : asset.uniforms)
        {
            if (u.type == ShaderUniformType::Texture2D && u.hasCustomSampler)
            {
                samplers[u.name] = CreateRef<Sampler>(u.samplerDesc);
            }
        }

        compileSuccess = true;
        compileError.clear();
        asset.compileSuccess = true;
        asset.compileError.clear();
        return true;
    }
};

}
