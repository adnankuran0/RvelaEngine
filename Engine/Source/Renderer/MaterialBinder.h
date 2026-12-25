#pragma once
#include "Renderer/GPUResourceManager.h"
#include "Renderer/Texture.h"
#include "Renderer/Shader.h"
#include "Renderer/GPUMaterial.h"
#include "Renderer/Renderer.h"
#include "Renderer/RenderStateCache.h"
#include "Asset/AssetManager.h"
#include "Asset/Types/TextureAsset.h"
#include <GLAD/gl.h>

namespace rv {

struct MaterialBinder
{
    static void BindCustomUniforms(
        Shader& shader,
        const GPUMaterial& mat,
        int startTextureSlot,
        int maxTextureSlot,
        bool bindEngineSamplers = false)
    {
        if (!mat.customShaderAsset || !mat.customShaderSet)
            return;

        const auto& shaderAsset = *mat.customShaderAsset;
        const auto& shaderSet = *mat.customShaderSet;
        auto& resMgr = Renderer::GetResourceManager();
        int nextSlot = startTextureSlot;

        for (const auto& uDef : shaderAsset.uniforms)
        {
            if (uDef.engineTexture != EngineTextureType::None)
            {
                if (bindEngineSamplers && uDef.hasCustomSampler)
                {
                    auto itSampler = shaderSet.samplers.find(uDef.name);
                    if (itSampler != shaderSet.samplers.end() && itSampler->second)
                    {
                        if (uDef.engineTexture == EngineTextureType::Screen)
                            itSampler->second->Bind(14);
                        else if (uDef.engineTexture == EngineTextureType::Depth)
                            itSampler->second->Bind(15);
                        else if (uDef.engineTexture == EngineTextureType::Normal)
                            itSampler->second->Bind(16);
                    }
                }
                continue;
            }

            CustomUniformValue val;
            if (auto it = mat.data.customUniforms.find(uDef.name); it != mat.data.customUniforms.end())
            {
                val = it->second;
            }
            else
            {
                val.type = uDef.type;
                val.floatVal = uDef.floatVal;
                val.intVal = uDef.intVal;
                val.boolVal = uDef.boolVal;
                val.vec2Val = uDef.vec2Val;
                val.vec3Val = uDef.vec3Val;
                val.vec4Val = uDef.vec4Val;
                val.textureUUID = uDef.textureUUID;
            }

            switch (uDef.type)
            {
            case ShaderUniformType::Float:
                shader.setFloat(uDef.name, val.floatVal);
                break;
            case ShaderUniformType::Int:
                shader.setInt(uDef.name, val.intVal);
                break;
            case ShaderUniformType::Bool:
                shader.setBool(uDef.name, val.boolVal);
                break;
            case ShaderUniformType::Vec2:
                shader.setVec2(uDef.name, val.vec2Val);
                break;
            case ShaderUniformType::Vec3:
            case ShaderUniformType::Color3:
                shader.setVec3(uDef.name, val.vec3Val);
                break;
            case ShaderUniformType::Vec4:
            case ShaderUniformType::Color4:
                shader.setVec4(uDef.name, val.vec4Val);
                break;
            case ShaderUniformType::Texture2D:
                if (nextSlot < maxTextureSlot)
                {
                    shader.setInt(uDef.name, nextSlot);
                    GLuint texID = resMgr.GetWhiteTexture().GetID();
                    if (auto itTex = mat.customTextureIDs.find(uDef.name); itTex != mat.customTextureIDs.end() && itTex->second != 0)
                        texID = itTex->second;
                    glBindTextureUnit(nextSlot, texID);

                    if (uDef.hasCustomSampler)
                    {
                        auto itSampler = shaderSet.samplers.find(uDef.name);
                        if (itSampler != shaderSet.samplers.end() && itSampler->second)
                            itSampler->second->Bind(nextSlot);
                    }
                    ++nextSlot;
                }
                break;
            }
        }
    }
    
};

}
