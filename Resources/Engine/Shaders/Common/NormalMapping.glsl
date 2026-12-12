#ifndef NORMAL_MAPPING_GLSL
#define NORMAL_MAPPING_GLSL

vec3 UnpackNormalRG(vec2 rg, float scale)
{
    vec2 xy = rg * 2.0 - 1.0;
    float z = sqrt(max(0.0, 1.0 - dot(xy, xy)));
    vec3 tn = vec3(xy * scale, z);
    float len = length(tn);
    return (len > 1e-5) ? (tn / len) : vec3(0.0, 0.0, 1.0);
}

mat3 BuildFastTBN(vec3 inNormal, vec3 inTangent, bool flipBackface)
{
    vec3 N = normalize(inNormal);
    vec3 T = normalize(inTangent);
    if (flipBackface && !gl_FrontFacing)
    {
        N = -N;
        T = -T;
    }
    vec3 B = normalize(cross(N, T));
    return mat3(T, B, N);
}

mat3 BuildFragmentTBN(vec3 worldPos, vec2 uv, vec3 inNormal, vec3 inTangent, bool flipBackface)
{
    vec3 N = normalize(inNormal);
    if (flipBackface && !gl_FrontFacing)
        N = -N;

    vec3 T = inTangent;
    vec3 B;
    if (dot(T, T) < 0.001)
    {
        vec3 dp1 = dFdx(worldPos);
        vec3 dp2 = dFdy(worldPos);
        vec2 duv1 = dFdx(uv);
        vec2 duv2 = dFdy(uv);

        vec3 dp2perp = cross(dp2, N);
        vec3 dp1perp = cross(N, dp1);
        T = dp2perp * duv1.x + dp1perp * duv2.x;
        B = dp2perp * duv1.y + dp1perp * duv2.y;

        float invmax = inversesqrt(max(dot(T, T), dot(B, B)));
        if (isinf(invmax) || isnan(invmax))
        {
            T = abs(N.z) < 0.999 ? normalize(cross(N, vec3(0.0, 0.0, 1.0))) : vec3(1.0, 0.0, 0.0);
            B = normalize(cross(N, T));
        }
        else
        {
            T = normalize(T * invmax);
            B = normalize(B * invmax);
        }
    }
    else
    {
        T = normalize(T);
        if (flipBackface && !gl_FrontFacing)
            T = -T;
        T = normalize(T - dot(T, N) * N);
        B = normalize(cross(N, T));
    }

    return mat3(T, B, N);
}

vec3 GetTriplanarWeights(vec3 normal, float sharpness)
{
    vec3 w = pow(max(abs(normal), vec3(1e-5)), vec3(sharpness));
    return w / max(0.00001, w.x + w.y + w.z);
}

vec4 SampleTriplanar(sampler2D tex, vec3 p, vec3 weights, vec3 dPdx, vec3 dPdy)
{
    vec2 uvX = p.zy * vec2(-1.0, 1.0);
    vec2 ddxX = dPdx.zy * vec2(-1.0, 1.0);
    vec2 ddyX = dPdy.zy * vec2(-1.0, 1.0);

    if (weights.y > 0.95) return textureGrad(tex, p.xz, dPdx.xz, dPdy.xz);
    if (weights.x > 0.95) return textureGrad(tex, uvX, ddxX, ddyX);
    if (weights.z > 0.95) return textureGrad(tex, p.xy, dPdx.xy, dPdy.xy);

    vec4 col = vec4(0.0);
    if (weights.x > 0.001) col += textureGrad(tex, uvX, ddxX, ddyX) * weights.x;
    if (weights.y > 0.001) col += textureGrad(tex, p.xz, dPdx.xz, dPdy.xz) * weights.y;
    if (weights.z > 0.001) col += textureGrad(tex, p.xy, dPdx.xy, dPdy.xy) * weights.z;
    return col;
}

vec3 SampleTriplanarNormal(sampler2D normTex, vec3 p, vec3 weights, vec3 dPdx, vec3 dPdy, vec3 geomNormal, float scale)
{
    vec3 s = vec3(geomNormal.x >= 0.0 ? 1.0 : -1.0,
                  geomNormal.y >= 0.0 ? 1.0 : -1.0,
                  geomNormal.z >= 0.0 ? 1.0 : -1.0);
    vec2 uvX = p.zy * vec2(-1.0, 1.0);
    vec2 ddxX = dPdx.zy * vec2(-1.0, 1.0);
    vec2 ddyX = dPdy.zy * vec2(-1.0, 1.0);

    if (weights.y > 0.95)
    {
        vec3 nY = UnpackNormalRG(textureGrad(normTex, p.xz, dPdx.xz, dPdy.xz).rg, scale);
        return normalize(vec3(nY.x, nY.z * s.y, nY.y));
    }
    if (weights.x > 0.95)
    {
        vec3 nX = UnpackNormalRG(textureGrad(normTex, uvX, ddxX, ddyX).rg, scale);
        return normalize(vec3(nX.z * s.x, nX.y, -nX.x * s.x));
    }
    if (weights.z > 0.95)
    {
        vec3 nZ = UnpackNormalRG(textureGrad(normTex, p.xy, dPdx.xy, dPdy.xy).rg, scale);
        return normalize(vec3(nZ.x, nZ.y, nZ.z * s.z));
    }

    vec3 res = vec3(0.0);
    if (weights.x > 0.001)
    {
        vec3 nX = UnpackNormalRG(textureGrad(normTex, uvX, ddxX, ddyX).rg, scale);
        res += vec3(nX.z * s.x, nX.y, -nX.x * s.x) * weights.x;
    }
    if (weights.y > 0.001)
    {
        vec3 nY = UnpackNormalRG(textureGrad(normTex, p.xz, dPdx.xz, dPdy.xz).rg, scale);
        res += vec3(nY.x, nY.z * s.y, nY.y) * weights.y;
    }
    if (weights.z > 0.001)
    {
        vec3 nZ = UnpackNormalRG(textureGrad(normTex, p.xy, dPdx.xy, dPdy.xy).rg, scale);
        res += vec3(nZ.x, nZ.y, nZ.z * s.z) * weights.z;
    }

    float len = length(res);
    return (len > 1e-5) ? (res / len) : geomNormal;
}

vec3 SampleNormalMapGrad(sampler2D normTex, vec2 uv, vec2 ddx, vec2 ddy, mat3 TBN, float scale)
{
    vec3 tangentNormal = UnpackNormalRG(textureGrad(normTex, uv, ddx, ddy).rg, scale);
    return normalize(TBN * tangentNormal);
}

#endif
