#ifndef LENS_FLARE_DATA_GLSL
#define LENS_FLARE_DATA_GLSL

struct FlareLightData
{
    vec2 uv;
    float depth;
    float scale;
    vec3 color;
    uint lightID;
    float edgeFade;
    float isDirectional;
    uint slotIndex;
    float _pad;
};

struct FlareVisibilityData
{
    uint lightID;
    float visibility;
    float _pad0;
    float _pad1;
};

#endif
