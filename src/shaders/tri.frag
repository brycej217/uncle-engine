#version 460
#extension GL_EXT_nonuniform_qualifier : require
#define PI 3.14159265359

layout(set = 0, binding = 1) uniform sampler2D textures[];

layout(set = 0, binding = 2) uniform UniformBuffer
{
    mat4 view;
    mat4 proj;
};

layout(push_constant) uniform PushConstants
{
    uint transformIndex;
    uint diffuseTextureIndex;
    uint normalTextureIndex;
    uint roughnessTextureIndex;
} pc;

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inTangent;
layout (location = 3) in vec2 inUv;
layout (location = 4) in vec3 inColor;
layout (location = 5) in vec3 inCamPos;

layout (location = 0) out vec4 outColor; // fragment output is user declared

// COOK-TORRANCE MICROFACET BRDF CONSTRUCTOR FUNCTIONS
// D(h): describes distribution of microfacet surfaces with orientation equal to half vector H
// i.e. the distribution of microfacets that could potentially contribute to the specular reflection
float DistributionGGX(float NdotH, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH2 = NdotH * NdotH;

    float nom = a2;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;

    return nom / denom;
}

// G: describes proportion of microfacet surfaces that are being shadowed or masked by other microfacets
// required for proper energy conservation as not all microfacets with the correct orientation will contribute energy
// due to these phenomena
float GeometrySmith(float NdotV, float NdotL, float roughness)
{
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;

    float ggx1 = NdotV / (NdotV * (1.0 - k) + k);
    float ggx2 = NdotL / (NdotL * (1.0 - k) + k);

    return ggx1 * ggx2;
}

// F: Fresnel-Schlick approximation, describes amount of energy from incoming direction reflected in outgoing direction
// based on incident and viewing angle
// Note: F0 represents reflectance at head-on angle, and thus the natural appearance of the surface
vec3 FresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(1.0 - cosTheta, 5.0);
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

    // calculate specular BRDF
    vec3 numerator = D * G * F;
    float denominator = 4.0 * NdotV * NdotL + 0.0001;
    vec3 specular = numerator / denominator;

    // energy conservation
    vec3 ks = F; // specular contribution
    vec3 kd = vec3(1.0, 1.0, 1.0) - ks; // diffuse contribution
    kd *= 1.0 - metallic; // fully metallic materials have no diffuse reflection (full absorbtion no scattering)
    
    // combine diffuse (Lambertian) and specular (Cook-Torrance) terms
    // multiply by incoming radiance and Lambertian falloff
    return (kd * baseColor.rgb / PI + specular) * radiance * NdotL;
}


void main()
{
    vec3 N = normalize(inNormal);

    // apply normal mapping if normal map is available
    if (pc.normalTextureIndex != -1)
    {
        // remap from [0, 1] to [-1, 1]: * 2 - 1
        vec3 tangentNormal = texture(textures[nonuniformEXT(pc.normalTextureIndex)], inUv).rgb * 2.0 - 1.0;

        // construct tangent-space to world-space transformation matrix (TBN)
        vec3 T = normalize(inTangent.xyz);
        vec3 B = normalize(cross(N, T)) * inTangent.w; 
        mat3x3 TBN = mat3x3(T, B, N);

        // transform normal from tangent space to world space
        N = normalize(TBN * tangentNormal);
    }

    // LIGHTING SETUP
    // calculate view direction
    vec3 V = normalize(inCamPos - inWorldPos);

    // calculate reflection vector
    vec3 R = reflect(-V, N);

    // MATERIAL SETUP
    // obtain base color from texture map
    vec4 baseColor = vec4(1.0, 1.0, 1.0, 1.0);
    if (pc.diffuseTextureIndex != -1)
    {
        baseColor = texture(textures[nonuniformEXT(pc.diffuseTextureIndex)], inUv);
    }

    float roughness = 1.0;
    float metallic = 0.0;
    // obtain metallic value from roughness map
    if (pc.roughnessTextureIndex != -1)
    {
        vec3 metallicRoughness =  texture(textures[nonuniformEXT(pc.roughnessTextureIndex)], inUv).rgb;
        roughness = metallicRoughness.g;
        metallic = metallicRoughness.b;
    }

    // Calculate F0 (reflectance at normal incidence)
    vec3 F0 = vec3(0.04, 0.04, 0.04); // dielectric default
    F0 = mix(F0, baseColor.rgb, metallic); // lerp F0 to how metallic the material is

    // initialize outgoing radiance accumulator
    vec3 Lo = vec3(0.0, 0.0, 0.0);

    // LIGHTING LOOP
    for (int i = 0; i < 6; ++i)
    {
        // TODO: add actual lights
        vec3 lightPos = vec3(0.0, i, 0.0);
        vec3 lightColor = vec3(1.0, 1.0, 1.0);

        // perform light vector calculations
        vec3 L = normalize(lightPos - inWorldPos);
        float distance = length(lightPos - inWorldPos); // calculate distance of unnormalized value
        float attenuation = 1.0 / (distance * distance); // inverse square falloff
        vec3 radiance = lightColor * attenuation; // magnitude of light ray

        Lo += CalculateLight(N, V, L, radiance, baseColor.rgb, roughness, metallic, F0);
    }

    // directional light
    {
        vec3 sunDir = normalize(vec3(-0.4, -1.0, -0.3));
        vec3 sunColor = vec3(1.0, 0.95, 0.85);
        float sunIntensity = 3.0;

        vec3 L = -sunDir;
        Lo += CalculateLight(N, V, L, sunColor * sunIntensity, baseColor.rgb, roughness, metallic, F0);
    }

    // AMBIENT LIGHTING
    // represents presence of low frequency lightColor
    vec3 ambient = vec3(0.03, 0.03, 0.03) * baseColor.rgb; // * ao?
    vec3 color = ambient + Lo; // + emissive?

    // TONE MAPPING
    // TODO

    outColor = vec4(color, baseColor.a);
}
