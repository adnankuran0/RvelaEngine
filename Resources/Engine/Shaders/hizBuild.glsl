#shader compute
#version 460 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(binding = 0) uniform sampler2D u_SrcDepth;
layout(r32f, binding = 0) writeonly uniform image2D u_DstImage;
layout(r32f, binding = 1) readonly uniform image2D u_SrcImage;

uniform ivec2 u_SrcSize;
uniform ivec2 u_DstSize;
uniform int u_IsFirstPass;

void main()
{
    ivec2 gid = ivec2(gl_GlobalInvocationID.xy);
    if (gid.x >= u_DstSize.x || gid.y >= u_DstSize.y)
        return;

    float maxDepth = 0.0;
    if (u_IsFirstPass != 0)
    {
        vec2 scale = vec2(u_SrcSize) / vec2(u_DstSize);
        ivec2 srcMin = ivec2(floor(vec2(gid) * scale));
        ivec2 srcMax = min(u_SrcSize - 1, ivec2(ceil(vec2(gid + ivec2(1)) * scale)) - 1);
        srcMax = max(srcMax, srcMin);
        for (int sy = srcMin.y; sy <= srcMax.y; ++sy)
        {
            for (int sx = srcMin.x; sx <= srcMax.x; ++sx)
            {
                maxDepth = max(maxDepth, texelFetch(u_SrcDepth, ivec2(sx, sy), 0).r);
            }
        }
    }
    else
    {
        ivec2 base = gid * 2;
        float d00 = imageLoad(u_SrcImage, min(base + ivec2(0, 0), u_SrcSize - 1)).r;
        float d10 = imageLoad(u_SrcImage, min(base + ivec2(1, 0), u_SrcSize - 1)).r;
        float d01 = imageLoad(u_SrcImage, min(base + ivec2(0, 1), u_SrcSize - 1)).r;
        float d11 = imageLoad(u_SrcImage, min(base + ivec2(1, 1), u_SrcSize - 1)).r;
        maxDepth = max(max(d00, d10), max(d01, d11));
    }

    imageStore(u_DstImage, gid, vec4(maxDepth, 0.0, 0.0, 0.0));
}
