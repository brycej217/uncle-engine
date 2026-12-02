#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

#define PI 3.14159265359

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inTangent;
layout(location = 3) in vec2 inUv;
layout(location = 4) in vec3 inColor;
layout(location = 5) flat in uint inMaterial;

layout(location = 0) out vec4 outColor;

// bindless fetch
vec4 SampleTexture(uint index, vec2 uv)
{
    return texture(textures[nonuniformEXT(index)], uv);
}

const float TERRAIN_MAX_HEIGHT = 1200.0; // match kAmplitude
const float UV_WORLD_SIZE = 6.0;

// layer slots in pc.terrain
const uint SAND = 0u, GRASS = 1u, DIRT = 2u, ROCK = 3u, SNOW = 4u, LAYERS = 5u;

float Hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float ValueNoise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(Hash12(i), Hash12(i + vec2(1, 0)), u.x),
        mix(Hash12(i + vec2(0, 1)), Hash12(i + vec2(1, 1)), u.x), u.y);
}

// which layers belong here
uint TerrainLayerAt(vec3 p, vec3 geoN)
{
    float big = ValueNoise(p.xz / 150.0) - 0.5;
    float fine = ValueNoise(p.xz / 6.0) - 0.5;

    float h = p.y / TERRAIN_MAX_HEIGHT + big * 0.08;
    float slope = 1.0 - geoN.y + big * 0.08 + fine * 0.15;

    if (h > 0.74 && slope < 0.45) return SNOW; // high up and flat enough to settle
    if (slope > 0.35 || h > 0.52) return ROCK; // cliffs, bare rock high up
    if (h > 0.35) return DIRT;
    if (h > 0.04) return GRASS;
    return SAND;
}

// one terrain layer at the mesh's uv
void SampleLayer(TerrainLayer L, vec2 uv, out vec3 albedo, out vec2 bump, out float rough, out float ao)
{
    uv *= UV_WORLD_SIZE / L.tiling; // mesh uv to layer repeats

    albedo = SampleTexture(L.albedo, uv).rgb;

    bump = SampleTexture(L.normal, uv).xy * 2.0 - 1.0; // tangent-space tilt
    if ((L.packing & LAYER_NORMAL_DX) != 0u) bump.y = -bump.y;

    vec3 t = SampleTexture(L.arm, uv).rgb;
    bool roughOnly = (L.packing & LAYER_ROUGH_ONLY) != 0u;
    rough = roughOnly ? t.r : t.g;
    ao = roughOnly ? 1.0 : t.r;
}

// D: distribution of microfacets aligned with the half vector H
float DistributionGGX(float NdotH, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}

// G: fraction of microfacets not shadowed/masked by others
float GeometrySmith(float NdotV, float NdotL, float roughness)
{
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    float ggxV = NdotV / (NdotV * (1.0 - k) + k);
    float ggxL = NdotL / (NdotL * (1.0 - k) + k);
    return ggxV * ggxL;
}

// F: Fresnel-Schlick; F0 = reflectance at normal incidence
vec3 FresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(1.0 - cosTheta, 5.0);
}

// Fresnel for ambient light, rough surfaces get less light
vec3 FresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness)
{
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(1.0 - cosTheta, 5.0);
}

vec2 EnvBRDFApprox(float roughness, float NdotV)
{
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4  r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    return vec2(-1.04, 1.04) * a004 + r.zw;
}

// fraction of sunlight reaching worldPos
float SunShadow(vec3 worldPos, vec3 geoN, vec3 L)
{
    // push the lookup point off the surface
    float NdotL = clamp(dot(geoN, L), 0.0, 1.0);
    vec3 p = worldPos + geoN * pc.frame.shadowNormalOffset * (1.0 - NdotL + 0.1);

    vec4 clip = pc.frame.lightViewProj * vec4(p, 1.0);
    vec3 ndc = clip.xyz / clip.w;
    vec2 uv = ndc.xy * 0.5 + 0.5;

    // outside the shadow box: treat as lit
    if (ndc.z > 1.0 || any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))))
        return 1.0;

    // 3x3 PCF
    float lit = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            lit += texture(shadowMap, vec3(uv + vec2(x, y) * pc.frame.shadowTexelSize, ndc.z));

    // soft fade at the map edge
    float edge = max(abs(ndc.x), abs(ndc.y));
    return mix(lit / 9.0, 1.0, smoothstep(0.85, 1.0, edge));
}

vec3 CalculateLight(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 baseColor, float roughness, float metallic, vec3 F0)
{
    vec3 H = normalize(V + L);

    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.0);
    float NdotH = max(dot(N, H), 0.0);
    float HdotV = max(dot(H, V), 0.0);

    float D = DistributionGGX(NdotH, roughness);
    float G = GeometrySmith(NdotV, NdotL, roughness);
    vec3  F = FresnelSchlick(HdotV, F0);

    vec3 specular = (D * G * F) / (4.0 * NdotV * NdotL + 0.0001);

    // energy conservation
    vec3 kd = (vec3(1.0) - F) * (1.0 - metallic);

    return (kd * baseColor / PI + specular) * radiance * NdotL;
}

// Specular anti-aliasing
float SpecularAntiAlias(vec3 N, float roughness)
{
    vec3  du = dFdx(N), dv = dFdy(N);
    float variance = 0.25 * (dot(du, du) + dot(dv, dv));
    float kernel = min(2.0 * variance, 0.18);
    float a = roughness * roughness;
    return sqrt(sqrt(clamp(a * a + kernel, 0.0, 1.0)));
}

const float FOG_DENSITY = 0.00000; // per meter

vec3 ApplyFog(vec3 color, vec3 worldPos)
{
    vec3  d = worldPos - pc.frame.cameraPos;
    float fog = 1.0 - exp(-length(d) * FOG_DENSITY);
    vec3  sky = SampleEnvironment(vec3(d.x, max(d.y, 0.0), d.z), 4.0); // blurred sky colour in that direction
    return mix(color, sky, fog);
}

void main()
{
    GPUMaterial material = pc.materials.m[inMaterial];
    vec3 geoN = normalize(inNormal); // geometric normal

    vec4  baseColor = vec4(1.0);
    float roughness = 1.0;
    float metallic = 0.0;
    float ao = 1.0;
    vec3  N = geoN;

    if ((material.flags & MATERIAL_TERRAIN) != 0u)
    {
        uint layer = TerrainLayerAt(inWorldPos, geoN);

        vec3 albedo; vec2 bump;
        SampleLayer(pc.terrain.l[layer], inUv, albedo, bump, roughness, ao);
        if (layer == SNOW || layer == DIRT) { albedo = vec3(1.0); bump = vec2(0.0); }

        baseColor = vec4(albedo, 1.0);
        roughness = max(roughness, 0.3); // natural ground is never mirror-like
        N = normalize(vec3(bump.x + geoN.x, geoN.y, bump.y + geoN.z));
    }
    else
    {
        if (material.diffuseTexture != NO_TEXTURE)
        {
            baseColor = SampleTexture(material.diffuseTexture, inUv);
            if (baseColor.a < 0.5) discard; // alpha cutout
        }

        if (material.roughnessTexture != NO_TEXTURE)
        {
            vec3 mr = SampleTexture(material.roughnessTexture, inUv).rgb;
            roughness = mr.g;
            metallic = mr.b;
        }

        if (material.normalTexture != NO_TEXTURE)
        {
            vec3 tangentNormal = SampleTexture(material.normalTexture, inUv).xyz * 2.0 - 1.0;

            // re-orthogonalize
            vec3 T = normalize(inTangent.xyz - N * dot(N, inTangent.xyz));
            vec3 B = cross(N, T) * inTangent.w;
            N = normalize(mat3(T, B, N) * tangentNormal);
        }
    }

    roughness = max(SpecularAntiAlias(N, roughness), 0.04);

    vec3 V = normalize(pc.frame.cameraPos - inWorldPos);
    vec3 F0 = mix(vec3(0.04), baseColor.rgb, metallic);

    vec3 Lo = vec3(0.0);

    float sunShadow = 1.0;

    // directional sun
    {
        vec3 L = -normalize(pc.frame.sunDir);
        sunShadow = SunShadow(inWorldPos, geoN, L);

        float NdotL = abs(dot(N, L));
        sunShadow *= clamp(NdotL + 2.0 * ao * ao - 1.0, 0.0, 1.0);
        Lo += sunShadow * CalculateLight(N, V, L, pc.frame.sunColor, baseColor.rgb, roughness, metallic, F0);
    }

    vec3 color = Lo; // direct sun only

    // environment lighting
    const bool ENV_LIGHTING = true;
    const float SHADOW_AMBIENT = 0.4;
    if (ENV_LIGHTING)
    {
        float NdotV = max(dot(N, V), 1e-4);
        vec3  R = reflect(-V, N);

        vec3 F = FresnelSchlickRoughness(NdotV, F0, roughness);
        vec3 kdIBL = (vec3(1.0) - F) * (1.0 - metallic);

        vec3 irradiance = SampleEnvironment(N, max(pc.frame.envMaxLod - 1.0, 0.0));
        vec3 diffuseIBL = kdIBL * irradiance * baseColor.rgb;

        vec3 prefiltered = min(SampleEnvironment(R, roughness * pc.frame.envMaxLod), vec3(64.0));
        vec2 envBRDF = EnvBRDFApprox(roughness, NdotV);
        vec3 specularIBL = prefiltered * (F0 * envBRDF.x + envBRDF.y);

        color = (diffuseIBL + specularIBL) * ao * mix(SHADOW_AMBIENT, 1.0, sunShadow) + Lo;
    }

    // haze over distance
    color = ApplyFog(color, inWorldPos);

    // tonemapping
    color = ToneMapACES(color * pc.frame.exposure);

    outColor = vec4(color, baseColor.a);
}