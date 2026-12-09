#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include "Core/GraphicsTypes.h"

namespace rv {

class CustomShaderGenerator
{
public:
    static bool GenerateGLSL(
        const std::string& rshaderSource,
        bool& outIsLit,
        ShaderRenderModes& outRenderModes,
        std::vector<ShaderUniformDef>& outUniforms,
        std::string& outGLSLSource,
        std::string& outError
    );

    static bool GenerateShadowGLSL(
        const std::string& rshaderSource,
        std::string& outDirShadowSource,
        std::string& outPointShadowSource,
        std::string& outError
    );

    static bool GenerateGBufferGLSL(
        const std::string& rshaderSource,
        std::string& outGBufferSource,
        std::string& outEntityBufferSource,
        std::string& outError
    );

private:
    static void ParseUniforms(
        const std::string& source,
        std::vector<ShaderUniformDef>& outUniforms,
        std::string& outCleanGlobals
    );
};

}
