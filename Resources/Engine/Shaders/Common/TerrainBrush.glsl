#ifndef TERRAIN_BRUSH_GLSL
#define TERRAIN_BRUSH_GLSL

vec3 ApplyTerrainBrushOverlay(vec3 color, vec3 worldPos, bool showRing, vec3 brushWorldPos, float brushRadius, float brushFalloff, vec4 brushColor)
{
    if (!showRing || brushRadius <= 0.01)
        return color;

    float d = length(worldPos.xz - brushWorldPos.xz);
    if (d > brushRadius * 1.05)
        return color;

    float ringThickness = max(max(0.04, brushRadius * 0.025), fwidth(d) * 1.5);
    float outerRing = 1.0 - smoothstep(0.0, ringThickness, abs(d - brushRadius));
    float innerRadius = brushRadius * clamp(1.0 - brushFalloff, 0.05, 0.95);
    float innerRing = (1.0 - smoothstep(0.0, ringThickness * 0.85, abs(d - innerRadius))) * 0.55;
    float fillAlpha = (d < brushRadius) ? (1.0 - d / brushRadius) * 0.12 : 0.0;
    float alphaOverlay = clamp(max(outerRing, innerRing) * brushColor.a + fillAlpha, 0.0, 0.9);
    return mix(color, brushColor.rgb, alphaOverlay);
}

#endif
