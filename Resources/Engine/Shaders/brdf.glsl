#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;
out vec2 texCoords;

void main()
{
    texCoords = aPos.xy * 0.5 + 0.5;
    gl_Position = vec4(aPos, 1.0);
}

#shader fragment
#version 460 core

out vec2 FragColor;
in vec2 texCoords;

#include "Common/IBLMath.glsl"

vec2 IntegrateBRDF(float NdotV, float roughness)
{
    vec3 V;
    V.x = sqrt(max(1.0 - NdotV * NdotV, 0.0));
    V.y = 0.0;
    V.z = NdotV;

    float A = 0.0;
    float B = 0.0;

    const vec3 N = vec3(0.0, 0.0, 1.0);
    const uint SAMPLE_COUNT = 1024u;

    for (uint i = 0u; i < SAMPLE_COUNT; ++i)
    {
        vec2 Xi = Hammersley(i, SAMPLE_COUNT);
        vec3 H = ImportanceSampleGGX(Xi, N, roughness);
        vec3 L = normalize(2.0 * dot(V, H) * H - V);

        float NdotL = max(L.z, 0.0);
        float NdotH = max(H.z, 0.0);
        float VdotH = max(dot(V, H), 0.0);

        if (NdotL > 0.0)
        {
            float G = GeometrySmith_IBL(N, V, L, roughness);
            float G_Vis = (G * VdotH) / max(NdotH * NdotV, 1e-5);
            float f = 1.0 - VdotH;
            float f2 = f * f;
            float Fc = f2 * f2 * f;

            A += (1.0 - Fc) * G_Vis;
            B += Fc * G_Vis;
        }
    }

    return vec2(A, B) / float(SAMPLE_COUNT);
}

void main()
{
    FragColor = IntegrateBRDF(texCoords.x, texCoords.y);
}
