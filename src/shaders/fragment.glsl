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

// D: distribution of microfacets aligned with the half vector H
float DistributionGGX(float NdotH, float roughness)
{
    float a  = roughness * roughness;
    float a2 = a * a;
    float d  = NdotH * NdotH * (a2 - 1.0) + 1.0;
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

// Fresnel for ambient light: rough surfaces get less of the bright  rim
vec3 FresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness)
{
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(1.0 - cosTheta, 5.0);
}

vec2 EnvBRDFApprox(float roughness, float NdotV)
{
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572,  0.022);
    const vec4 c1 = vec4( 1.0,  0.0425,  1.04,  -0.04);
    vec4  r    = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    return vec2(-1.04, 1.04) * a004 + r.zw;
}

// fraction of sunlight reaching worldPos: 1 = lit, 0 = fully shadowed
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
    
    // return soft shadow at map edge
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

void main()
{
    GPUMaterial material = pc.materials.m[inMaterial];

    vec4 baseColor = vec4(1.0);
    if (material.diffuseTexture != NO_TEXTURE)
    {
        baseColor = SampleTexture(material.diffuseTexture, inUv);
    }
        
    float roughness = 1.0;
    float metallic  = 0.0;
    if (material.roughnessTexture != NO_TEXTURE)
    {
        vec3 mr = SampleTexture(material.roughnessTexture, inUv).rgb;
        roughness = mr.g;
        metallic = mr.b;
    }
    roughness = max(roughness, 0.04);

    vec3 N = normalize(inNormal);
    if (material.normalTexture != NO_TEXTURE)
    {
        vec3 tangentNormal = SampleTexture(material.normalTexture, inUv).xyz * 2.0 - 1.0; // [0,1] -> [-1,1]

        // re-orthogonalize
        vec3 T = normalize(inTangent.xyz - N * dot(N, inTangent.xyz));
        vec3 B = cross(N, T) * inTangent.w; // w restores handedness for mirrored UVs
        N = normalize(mat3(T, B, N) * tangentNormal);
    }

    vec3 V  = normalize(pc.frame.cameraPos - inWorldPos);
    vec3 F0 = mix(vec3(0.04), baseColor.rgb, metallic); // dielectrics 4%, metals tint by base color

    vec3 Lo = vec3(0.0);

    // TODO: replace with a light buffer
    for (int i = 0; i < 6; ++i)
    {
        vec3  lightPos    = vec3(0.0, float(i), 0.0);
        vec3  lightColor  = vec3(1.0);
        vec3  toLight     = lightPos - inWorldPos;
        float dist        = length(toLight);
        vec3  radiance    = lightColor / (dist * dist); // inverse-square falloff
        Lo += CalculateLight(N, V, toLight / dist, radiance, baseColor.rgb, roughness, metallic, F0);
    }

    // directional sun (shadowed)
    {
        vec3 L = -normalize(pc.frame.sunDir);
        float shadow = SunShadow(inWorldPos, normalize(inNormal), L);
        Lo += shadow * CalculateLight(N, V, L, pc.frame.sunColor, baseColor.rgb, roughness, metallic, F0);
    }

    // environment mapping
    float NdotV = max(dot(N, V), 1e-4);
    vec3  R     = reflect(-V, N);

    vec3 F = FresnelSchlickRoughness(NdotV, F0, roughness);
    vec3 kdIBL = (vec3(1.0) - F) * (1.0 - metallic);

    vec3 irradiance  = SampleEnvironment(N, max(pc.frame.envMaxLod - 1.0, 0.0));
    vec3 diffuseIBL  = kdIBL * irradiance * baseColor.rgb;

    vec3 prefiltered = SampleEnvironment(R, roughness * pc.frame.envMaxLod);
    vec2 envBRDF  = EnvBRDFApprox(roughness, NdotV);
    vec3 specularIBL = prefiltered * (F0 * envBRDF.x + envBRDF.y);

    vec3 color = diffuseIBL + specularIBL + Lo;

    // tonemapping
    color = ToneMapACES(color * pc.frame.exposure);

    outColor = vec4(color, baseColor.a);
}