#shader compute
#version 460 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

#include "Common/Camera.glsl"

layout(binding = 0) uniform sampler3D u_ScatteringVolume;
layout(rgba16f, binding = 0) writeonly uniform image3D u_IntegratedVolume;

uniform ivec3 u_GridSize;
uniform float u_FogNear;
uniform float u_FogFar;
uniform float u_Intensity;

float SliceToDepth(float sliceNorm)
{
    return u_FogNear * pow(u_FogFar / u_FogNear, sliceNorm);
}

void main()
{
    ivec2 id = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(id, u_GridSize.xy)))
        return;

    vec2 uv = (vec2(id) + 0.5) / vec2(u_GridSize.xy);
    vec4 viewRay4 = invProjection * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    vec3 viewDir = normalize(viewRay4.xyz / viewRay4.w);
    float cosTheta = max(-viewDir.z, 0.1);

    vec3 accumScattering = vec3(0.0);
    float transmittance = 1.0;
    float prevDepth = u_FogNear;

    for (int z = 0; z < u_GridSize.z; ++z)
    {
        float nextDepth = SliceToDepth(float(z + 1) / float(u_GridSize.z));
        float sliceThickness = max(nextDepth - prevDepth, 0.0) / cosTheta;
        prevDepth = nextDepth;

        vec4 data = texelFetch(u_ScatteringVolume, ivec3(id, z), 0);
        vec3 scattering = data.rgb;
        float extinction = max(data.a, 1e-5);

        float stepTransmittance = exp(-extinction * sliceThickness);
        vec3 integScattering = (scattering - scattering * stepTransmittance) / extinction;

        accumScattering += transmittance * integScattering;
        transmittance *= stepTransmittance;

        imageStore(u_IntegratedVolume, ivec3(id, z), vec4(accumScattering * u_Intensity, transmittance));
    }
}
