#ifndef MATERIAL_UBO_GLSL
#define MATERIAL_UBO_GLSL

layout(std140, binding = 3) uniform MaterialUBO
{
    vec4 u_MatAlbedoColor;
    vec4 u_MatEmissiveColorIntensity;
    vec4 u_MatPBRParams;
    vec4 u_MatSurfaceParams;
    vec4 u_MatUVScaleOffset;
    uvec4 u_MatFlags;
    vec4 u_MatSSSParams;
    vec4 u_MatToonShadeParams;
    vec4 u_MatToonRimParams;
    vec4 u_MatToonLightParams;
};

#define albedoColor         u_MatAlbedoColor
#define emmisiveColor       u_MatEmissiveColorIntensity.rgb
#define emmisiveIntensity   u_MatEmissiveColorIntensity.a
#define metallicValue       u_MatPBRParams.x
#define roughnessValue      u_MatPBRParams.y
#define aoValue             u_MatPBRParams.z
#define specularIntensity   u_MatPBRParams.w
#define normalScale         u_MatSurfaceParams.x
#define heightScale         u_MatSurfaceParams.y
#define alphaCutoff         u_MatSurfaceParams.z
#define triplanarSharpness  u_MatSurfaceParams.w
#define UVScale             u_MatUVScaleOffset.xy
#define UVOffset            u_MatUVScaleOffset.zw

#define useAlbedoMap        ((u_MatFlags.x & 1u) != 0u)
#define useNormalMap        ((u_MatFlags.x & 2u) != 0u)
#define useMetallicMap      ((u_MatFlags.x & 4u) != 0u)
#define useRoughnessMap     ((u_MatFlags.x & 8u) != 0u)
#define useAOMap            ((u_MatFlags.x & 16u) != 0u)
#define useHeightMap        ((u_MatFlags.x & 32u) != 0u)
#define useARMMap           ((u_MatFlags.x & 64u) != 0u)
#define invertHeight        ((u_MatFlags.x & 128u) != 0u)
#define useEmissiveMap          ((u_MatFlags.x & 256u) != 0u)
#define useSubsurfScatterMap    ((u_MatFlags.x & 512u) != 0u)

#define shadingMode             int((u_MatFlags.y & 1u) | ((u_MatFlags.y & 64u) >> 5u))
#define receiveShadows          ((u_MatFlags.y & 2u) != 0u)
#define useTriplanar            ((u_MatFlags.y & 4u) != 0u)
#define useWorldTriplanar       ((u_MatFlags.y & 8u) != 0u)
#define subsurfScatterEnabled   ((u_MatFlags.y & 16u) != 0u)
#define subsurfScatterSkinMode  ((u_MatFlags.y & 32u) != 0u)

#define subsurfScatterStrength  u_MatSSSParams.x
#define toonShadeColor          u_MatToonShadeParams.rgb
#define toonThreshold           u_MatToonShadeParams.a
#define toonRimColor            u_MatToonRimParams.rgb
#define toonRimStrength         u_MatToonRimParams.a
#define toonSmoothness          u_MatToonLightParams.x
#define toonSpecularStrength    u_MatToonLightParams.y

#define transparencyMode    int(u_MatFlags.z)
#define billboardMode       int(u_MatFlags.w)

#endif
