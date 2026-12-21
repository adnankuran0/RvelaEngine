#shader vertex
#version 460 core
layout(location = 0) in vec3 aPosition;
out vec3 TexCoords;

uniform mat4 u_Projection;
uniform mat4 u_View;

void main()
{
    TexCoords = aPosition;
    mat4 viewNoTranslation = mat4(mat3(u_View));
    vec4 pos = u_Projection * viewNoTranslation * vec4(aPosition, 1.0);
    gl_Position = pos.xyww;
}

#shader fragment
#version 460 core

in vec3 TexCoords;
out vec4 FragColor;

layout(std140, binding = 4) uniform DynamicSkyUBO
{
    vec4 u_SunDirPhase;
    vec4 u_MoonDirStarRot;
    vec4 u_SkyTintTime;
    vec4 u_HorizonTintRayleigh;
    vec4 u_GroundColorMie;
    vec4 u_NightTintMieAniso;
    vec4 u_SunColorDiskSize;
    vec4 u_MoonColorDiskSize;
    vec4 u_AtmosphereSunMoon;
    vec4 u_NightAndEarthshine;
    vec4 u_CumulusParams;
    vec4 u_CirrusAndScattering;
    vec4 u_WindAndFlags;
};

#define u_SunDir             u_SunDirPhase.xyz
#define u_MoonPhase          u_SunDirPhase.w
#define u_MoonDir            u_MoonDirStarRot.xyz
#define u_StarRotation       u_MoonDirStarRot.w
#define u_SkyTint            u_SkyTintTime.xyz
#define u_ElapsedTime        u_SkyTintTime.w
#define u_HorizonTint        u_HorizonTintRayleigh.xyz
#define u_RayleighStrength   u_HorizonTintRayleigh.w
#define u_GroundColor        u_GroundColorMie.xyz
#define u_MieStrength        u_GroundColorMie.w
#define u_NightTint          u_NightTintMieAniso.xyz
#define u_MieAnisotropy      u_NightTintMieAniso.w
#define u_SunColor           u_SunColorDiskSize.xyz
#define u_SunDiskSize        u_SunColorDiskSize.w
#define u_MoonColor          u_MoonColorDiskSize.xyz
#define u_MoonDiskSize       u_MoonColorDiskSize.w
#define u_Turbidity          u_AtmosphereSunMoon.x
#define u_AtmosphereExposure u_AtmosphereSunMoon.y
#define u_SunIntensity       u_AtmosphereSunMoon.z
#define u_MoonIntensity      u_AtmosphereSunMoon.w
#define u_MoonEarthshine     u_NightAndEarthshine.x
#define u_StarIntensity      u_NightAndEarthshine.y
#define u_StarTwinkleSpeed   u_NightAndEarthshine.z
#define u_MilkyWayIntensity  u_NightAndEarthshine.w
#define u_CumulusCoverage    u_CumulusParams.x
#define u_CumulusDensity     u_CumulusParams.y
#define u_CumulusScale       u_CumulusParams.z
#define u_CumulusSpeed       u_CumulusParams.w
#define u_CirrusCoverage     u_CirrusAndScattering.x
#define u_CirrusScale        u_CirrusAndScattering.y
#define u_CirrusSpeed        u_CirrusAndScattering.z
#define u_CloudScattering    u_CirrusAndScattering.w
#define u_WindDir            u_WindAndFlags.xy
#define u_CloudMode          int(u_WindAndFlags.z)
#define u_IsIBLCapture       int(u_WindAndFlags.w)

#include "Common/Constants.glsl"

float hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float hash13(vec3 p3)
{
    p3 = fract(p3 * 0.1031);
    p3 += dot(p3, p3.zyx + 31.32);
    return fract((p3.x + p3.y) * p3.z);
}

vec3 hash33(vec3 p3)
{
    p3 = fract(p3 * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yxz + 33.33);
    return fract((p3.xxy + p3.yxx) * p3.zyx);
}

float noise2D(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float a = hash12(i);
    float b = hash12(i + vec2(1.0, 0.0));
    float c = hash12(i + vec2(0.0, 1.0));
    float d = hash12(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float noise3D(vec3 p)
{
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = f * f * (3.0 - 2.0 * f);

    float n000 = hash13(i + vec3(0.0, 0.0, 0.0));
    float n100 = hash13(i + vec3(1.0, 0.0, 0.0));
    float n010 = hash13(i + vec3(0.0, 1.0, 0.0));
    float n110 = hash13(i + vec3(1.0, 1.0, 0.0));
    float n001 = hash13(i + vec3(0.0, 0.0, 1.0));
    float n101 = hash13(i + vec3(1.0, 0.0, 1.0));
    float n011 = hash13(i + vec3(0.0, 1.0, 1.0));
    float n111 = hash13(i + vec3(1.0, 1.0, 1.0));

    float nx00 = mix(n000, n100, u.x);
    float nx10 = mix(n010, n110, u.x);
    float nx01 = mix(n001, n101, u.x);
    float nx11 = mix(n011, n111, u.x);

    float nxy0 = mix(nx00, nx10, u.y);
    float nxy1 = mix(nx01, nx11, u.y);

    return mix(nxy0, nxy1, u.z);
}

float fbm2D(vec2 p, int octaves)
{
    float value = 0.0;
    float amp = 0.5;
    mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    for (int i = 0; i < octaves; ++i)
    {
        value += amp * noise2D(p);
        p = rot * p * 2.03 + vec2(17.1, 31.7);
        amp *= 0.5;
    }
    return value;
}

float fbm3D(vec3 p, int octaves)
{
    float value = 0.0;
    float amp = 0.5;
    for (int i = 0; i < octaves; ++i)
    {
        value += amp * noise3D(p);
        p = p * 2.07 + vec3(13.1, 7.7, 19.3);
        amp *= 0.5;
    }
    return value;
}

float SampleCumulus2D(vec2 p, float threshold)
{
    float baseFbm = fbm2D(p, 5);
    float detailFbm = fbm2D(p * 2.6 + vec2(5.3, 9.1), 3);

    float density = baseFbm * 0.78 + detailFbm * 0.22;
    return smoothstep(threshold - 0.04, threshold + 0.34, density);
}

float RayleighPhase(float cosTheta)
{
    return (3.0 / (16.0 * PI)) * (1.0 + cosTheta * cosTheta);
}

float HenyeyGreensteinPhase(float cosTheta, float g)
{
    float g2 = g * g;
    float denom = max(1.0 + g2 - 2.0 * g * cosTheta, 0.0001);
    return (1.0 - g2) / (4.0 * PI * pow(denom, 1.5));
}

float OpticalDepth(float cosZenith)
{
    float y = max(cosZenith, 0.0);
    return 1.0 / (y + 0.085 * pow(y + 0.15, -0.35));
}

vec3 RotateY(vec3 v, float angle)
{
    float c = cos(angle);
    float s = sin(angle);
    return vec3(v.x * c - v.z * s, v.y, v.x * s + v.z * c);
}

vec3 ComputeAtmosphere(vec3 dir, vec3 sunDir, vec3 moonDir, out vec3 sunTransmittance)
{
    float viewY = max(dir.y, 0.0);
    float sunY = sunDir.y;

    vec3 betaR = vec3(0.0058, 0.0135, 0.0331) * u_RayleighStrength;
    vec3 betaM = vec3(0.0035, 0.0035, 0.0035) * u_MieStrength * u_Turbidity;

    float odView = OpticalDepth(viewY) * 18.0;
    float odSun = OpticalDepth(max(sunY, -0.08)) * 18.0;

    sunTransmittance = exp(-(betaR * odSun * 1.15 + betaM * odSun * 0.65));
    vec3 viewTransmittance = exp(-(betaR * odView * 0.55 + betaM * odView * 0.35));

    float cosSun = dot(dir, sunDir);
    float phaseR = RayleighPhase(cosSun);
    float phaseM = HenyeyGreensteinPhase(cosSun, clamp(u_MieAnisotropy, 0.0, 0.98));

    vec3 scatterR = betaR * phaseR * 22.0;
    vec3 scatterM = betaM * phaseM * 16.0;

    float sunVisibility = smoothstep(-0.14, 0.08, sunY);
    vec3 sunInscatter = (scatterR + scatterM) * sunTransmittance * (1.0 - viewTransmittance * 0.65) * 18.0 * sunVisibility;

    float dayLift = smoothstep(-0.06, 0.24, sunY);
    float horizonWide = pow(1.0 - viewY, 3.0);
    float horizonTight = pow(1.0 - viewY, 7.0);
    vec3 zenithFill = vec3(0.08, 0.22, 0.66);
    vec3 midFill = vec3(0.28, 0.50, 0.88);
    vec3 horizonHazeCol = vec3(0.76, 0.85, 0.94);
    vec3 multiScatter = mix(zenithFill, midFill, horizonWide) * 0.62;
    multiScatter = mix(multiScatter, horizonHazeCol * (0.72 + 0.28 * u_HorizonTint), horizonTight * 0.85);
    float hazeBoost = clamp(0.65 + 0.35 * u_Turbidity, 0.5, 1.8);
    vec3 dayMultiScatter = multiScatter * dayLift * sunTransmittance * hazeBoost;

    float horizonFactor = pow(1.0 - viewY, 4.0);
    float twilightFactor = exp(-pow((sunY - 0.01) / 0.11, 2.0));
    vec3 horizonGlow = u_HorizonTint * vec3(1.1, 0.52, 0.25) * horizonFactor * twilightFactor * (0.45 + 0.55 * max(cosSun, 0.0)) * 0.85;

    vec3 daySky = ((sunInscatter + dayMultiScatter) * u_SkyTint) + horizonGlow;

    float nightFactor = 1.0 - smoothstep(-0.14, 0.06, sunY);
    float moonVis = smoothstep(-0.08, 0.12, moonDir.y);
    float cosMoon = dot(dir, moonDir);
    float moonPhaseM = HenyeyGreensteinPhase(cosMoon, 0.72);
    float moonIllum = 0.2 + 0.8 * u_MoonPhase;
    vec3 moonScatter = u_MoonColor * (betaR * 0.6 + betaM * moonPhaseM * 4.5) * moonVis * moonIllum * 0.65;

    vec3 nightSky = (u_NightTint * (0.7 + 0.6 * horizonFactor) + moonScatter) * nightFactor;

    vec3 skyColor = daySky + nightSky;

    if (dir.y < 0.0)
    {
        float groundFade = smoothstep(0.0, -0.06, dir.y);
        float dayLevel = smoothstep(-0.10, 0.15, sunY);
        vec3 litGround = u_GroundColor * (mix(0.12, 1.0, dayLevel) * (0.5 + 0.5 * max(sunY, 0.0)));
        float mist = exp(dir.y * 18.0) * 0.35;
        vec3 groundWithMist = mix(litGround, skyColor, mist);
        skyColor = mix(skyColor, groundWithMist, groundFade);
    }

    return max(skyColor * u_AtmosphereExposure, vec3(0.0));
}

vec3 ComputeStarfield(vec3 dir, float nightFactor)
{
    if (nightFactor <= 0.001 || dir.y < -0.05)
        return vec3(0.0);

    vec3 starDir = RotateY(dir, u_StarRotation);
    float horizonFade = smoothstep(-0.02, 0.25, dir.y);

    vec3 totalStars = vec3(0.0);

    for (int layer = 0; layer < 2; ++layer)
    {
        float scale = (layer == 0) ? 140.0 : 260.0;
        vec3 p = starDir * scale;
        vec3 cell = floor(p);
        vec3 f = fract(p) - 0.5;

        vec3 rnd = hash33(cell + float(layer) * 43.17);
        float densityThreshold = (layer == 0) ? 0.965 : 0.975;

        if (rnd.x > densityThreshold)
        {
            vec3 offset = (rnd - 0.5) * 0.65;
            float dist = length(f - offset);
            float size = mix(0.04, 0.14, fract(rnd.y * 17.3));
            float starMask = smoothstep(size, 0.0, dist);

            float twinkle = 0.72 + 0.28 * sin(u_ElapsedTime * u_StarTwinkleSpeed + rnd.z * 62.83);

            vec3 warmStar = vec3(1.0, 0.78, 0.55);
            vec3 coolStar = vec3(0.75, 0.88, 1.0);
            vec3 starCol = mix(warmStar, coolStar, rnd.y);

            float brightness = pow(fract(rnd.z * 31.7), 2.0) * (layer == 0 ? 1.8 : 0.9);
            totalStars += starCol * starMask * twinkle * brightness;
        }
    }

    vec3 milkyWay = vec3(0.0);
    if (u_MilkyWayIntensity > 0.001)
    {
        vec3 mwDir = normalize(vec3(
            starDir.x * 0.866 - starDir.y * 0.5,
            starDir.x * 0.5 + starDir.y * 0.866,
            starDir.z
        ));
        float band = exp(-pow(mwDir.y * 4.2, 2.0));
        if (band > 0.01)
        {
            float dust = fbm3D(mwDir * 5.5, 4);
            float fineDust = fbm3D(mwDir * 14.0 + 3.1, 3);
            float mwMask = band * smoothstep(0.28, 0.78, dust) * (1.0 - 0.55 * smoothstep(0.45, 0.80, fineDust));

            vec3 mwCore = vec3(0.45, 0.40, 0.55);
            vec3 mwEdge = vec3(0.18, 0.24, 0.42);
            milkyWay = mix(mwEdge, mwCore, smoothstep(0.3, 0.8, dust)) * mwMask * u_MilkyWayIntensity * 0.35;
        }
    }

    return (totalStars * u_StarIntensity + milkyWay) * nightFactor * horizonFade;
}

vec3 ComputeSunDisk(vec3 dir, vec3 sunDir, vec3 sunTransmittance)
{
    if (dir.y < -0.05)
        return vec3(0.0);

    float cosAngle = dot(dir, sunDir);
    float angularRadius = 0.0093 * max(u_SunDiskSize, 0.1);
    float cosRadius = cos(angularRadius);

    float disk = smoothstep(cosRadius - 0.00015, cosRadius + 0.00005, cosAngle);
    float corona = pow(max(cosAngle, 0.0), 420.0) * 0.35;

    float intensityScale = (u_IsIBLCapture != 0) ? min(u_SunIntensity, 6.0) : u_SunIntensity;
    float horizonFade = smoothstep(-0.04, 0.04, dir.y);

    return u_SunColor * sunTransmittance * (disk * intensityScale + corona * intensityScale * 0.25) * horizonFade;
}

vec3 ComputeMoonDisk(vec3 dir, vec3 moonDir, float nightFactor, out float moonMask)
{
    moonMask = 0.0;
    if (dir.y < -0.05 || moonDir.y < -0.08)
        return vec3(0.0);

    float angularRadius = 0.0098 * max(u_MoonDiskSize, 0.1);
    float cosAngle = dot(dir, moonDir);
    float cosRadius = cos(angularRadius);

    float horizonFade = smoothstep(-0.04, 0.06, dir.y);
    float halo = pow(max(cosAngle, 0.0), 180.0) * 0.08 * (0.2 + 0.8 * u_MoonPhase);
    vec3 haloColor = u_MoonColor * halo * horizonFade;

    if (cosAngle < cosRadius - 0.0002)
        return haloColor;

    moonMask = smoothstep(cosRadius - 0.00015, cosRadius + 0.00005, cosAngle);

    vec3 upRef = abs(moonDir.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 right = normalize(cross(upRef, moonDir));
    vec3 up = cross(moonDir, right);

    vec2 localUV = vec2(dot(dir, right), dot(dir, up)) / sin(angularRadius);
    float r2 = dot(localUV, localUV);
    float z = sqrt(max(1.0 - r2, 0.0));
    vec3 sphereNormal = normalize(vec3(localUV.x, localUV.y, z));

    float maria = fbm3D(sphereNormal * 2.8 + vec3(1.4, 2.1, 0.7), 4);
    float craters = fbm3D(sphereNormal * 12.0, 3);
    float albedo = mix(0.45, 0.95, smoothstep(0.32, 0.68, maria)) * (0.85 + 0.25 * craters);

    float phaseAngle = (1.0 - clamp(u_MoonPhase, 0.0, 1.0)) * PI;
    vec3 phaseLightDir = normalize(vec3(sin(phaseAngle), 0.12, cos(phaseAngle)));

    float ndotl = max(dot(sphereNormal, phaseLightDir), 0.0);
    float lit = ndotl + u_MoonEarthshine;

    float dayFade = mix(0.22, 1.0, nightFactor);
    vec3 diskColor = u_MoonColor * albedo * lit * u_MoonIntensity * moonMask * dayFade * horizonFade;

    return mix(haloColor, diskColor, moonMask);
}

vec4 ComputeProceduralClouds(vec3 dir, vec3 sunDir, vec3 moonDir, vec3 sunTransmittance, vec3 skyColor, float dayFactor, float nightFactor)
{
    if (u_CloudMode != 1 || dir.y <= 0.005)
        return vec4(0.0);

    vec2 wind = length(u_WindDir) > 0.001 ? normalize(u_WindDir) : vec2(1.0, 0.0);
    float horizonFade = smoothstep(0.005, 0.14, dir.y);
    float aerialFactor = pow(1.0 - max(dir.y, 0.0), 4.5) * 0.72;

    vec2 domeUV = dir.xz / (dir.y + 0.16);

    vec3 lightDir = (sunDir.y > -0.05) ? sunDir : moonDir;
    vec3 lightColor = (sunDir.y > -0.05)
        ? (sunTransmittance * u_SunColor * 1.95)
        : (u_MoonColor * (0.2 + 0.8 * u_MoonPhase) * 0.45);

    float cosLight = dot(dir, lightDir);
    float hgForward = HenyeyGreensteinPhase(cosLight, 0.62) * 2.2 * u_CloudScattering;
    float silverLining = pow(max(cosLight, 0.0), 8.0) * 0.25 * u_CloudScattering;

    vec3 cirrusCol = vec3(0.0);
    float cirrusAlpha = 0.0;
    if (u_CirrusCoverage > 0.01)
    {
        vec2 cUV = domeUV * 0.42 * u_CirrusScale + wind * (u_ElapsedTime * u_CirrusSpeed);
        vec2 stretchedUV = cUV * vec2(1.85, 0.65);

        float n1 = fbm2D(stretchedUV, 4);
        float n2 = fbm2D(stretchedUV * 2.3 + vec2(n1 * 1.4, -n1 * 0.8), 3);
        float streaks = n1 * 0.55 + n2 * 0.45;
        float cirrusThreshold = 1.0 - u_CirrusCoverage * 0.72;
        float cirrusShape = smoothstep(cirrusThreshold, min(cirrusThreshold + 0.34, 0.98), streaks);

        cirrusAlpha = cirrusShape * 0.28 * horizonFade;

        vec3 cirrusAmbient = mix(u_NightTint * 2.2, vec3(0.68, 0.78, 0.92) * u_SkyTint, dayFactor);
        vec3 cirrusLit = cirrusAmbient + lightColor * (0.42 + hgForward * 0.22);
        cirrusCol = mix(cirrusLit, skyColor, aerialFactor * 0.85);
    }

    vec3 cumulusCol = vec3(0.0);
    float cumulusAlpha = 0.0;
    if (u_CumulusCoverage > 0.01 && u_CumulusDensity > 0.01)
    {
        vec2 mUV = domeUV * 0.85 * u_CumulusScale + wind * (u_ElapsedTime * u_CumulusSpeed * 1.5);
        float threshold = mix(0.80, 0.42, clamp(u_CumulusCoverage, 0.0, 1.0));

        float shape = SampleCumulus2D(mUV, threshold);
        cumulusAlpha = clamp(pow(shape, 1.15) * clamp(u_CumulusDensity * 1.65, 0.0, 1.0), 0.0, 1.0) * horizonFade;

        if (cumulusAlpha > 0.001)
        {
            vec2 lightStepDir = lightDir.xz / max(abs(lightDir.y) + 0.35, 0.35);

            float s1 = fbm2D(mUV + lightStepDir * 0.08, 3);
            float s2 = fbm2D(mUV + lightStepDir * 0.22, 3);
            float opticalDepth = (max(s1 - threshold, 0.0) * 1.1 + max(s2 - threshold, 0.0) * 1.5) * u_CumulusDensity * 3.8;

            float beer = exp(-opticalDepth);
            float multiScatterLift = exp(-opticalDepth * 0.28) * 0.54;
            float lightEnergy = clamp(beer * 0.82 + multiScatterLift * 0.65, 0.0, 1.15);

            vec3 cloudAmbientBase = mix(u_NightTint * 1.8, vec3(0.38, 0.48, 0.64) * u_SkyTint, dayFactor);
            vec3 cloudAmbientTop = mix(u_NightTint * 2.5, vec3(0.68, 0.78, 0.90) * u_SkyTint, dayFactor);
            vec3 ambient = mix(cloudAmbientBase, cloudAmbientTop, smoothstep(0.15, 0.85, beer));

            vec3 direct = lightColor * (lightEnergy * 0.58 + (hgForward * 0.35 + silverLining) * beer);
            vec3 rawCumulusCol = ambient * (0.55 + 0.45 * (1.0 - shape * 0.55)) + direct;

            cumulusCol = mix(rawCumulusCol, skyColor, aerialFactor);
        }
    }

    float combinedAlpha = clamp(cumulusAlpha + cirrusAlpha * (1.0 - cumulusAlpha), 0.0, 1.0);
    vec3 combinedColor = (combinedAlpha > 0.0001)
        ? (cumulusCol * cumulusAlpha + cirrusCol * cirrusAlpha * (1.0 - cumulusAlpha)) / combinedAlpha
        : vec3(0.0);

    return vec4(combinedColor, combinedAlpha);
}

void main()
{
    vec3 dir = normalize(TexCoords);

    vec3 sunTransmittance;
    vec3 skyColor = ComputeAtmosphere(dir, u_SunDir, u_MoonDir, sunTransmittance);

    float dayFactor = smoothstep(-0.08, 0.18, u_SunDir.y);
    float nightFactor = 1.0 - smoothstep(-0.14, 0.06, u_SunDir.y);

    vec3 stars = ComputeStarfield(dir, nightFactor);

    float moonMask = 0.0;
    vec3 moon = ComputeMoonDisk(dir, u_MoonDir, nightFactor, moonMask);
    vec3 sun = ComputeSunDisk(dir, u_SunDir, sunTransmittance);

    vec3 background = skyColor + stars * (1.0 - moonMask) + moon + sun;

    vec4 clouds = ComputeProceduralClouds(dir, u_SunDir, u_MoonDir, sunTransmittance, skyColor, dayFactor, nightFactor);
    vec3 finalColor = mix(background, clouds.rgb, clouds.a);

    FragColor = vec4(max(finalColor, vec3(0.0)), 1.0);
}
