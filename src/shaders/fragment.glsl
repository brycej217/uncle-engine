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

// ============================================================================
// terrain
// ============================================================================

const float TERRAIN_MAX_HEIGHT = 1200.0; // match kAmplitude
const float BLEND_DEPTH        = 0.2;    // how far "taller" layers poke through at transitions
const float NORMAL_STRENGTH    = 1.5;    // >1 exaggerates terrain normal maps
const float ANTI_TILE_SCALE    = 0.25;   // how fast the random offsets change (per texture repeat)

// layer slots in pc.terrain (order must match TerrainMaterial on the C++ side)
const uint SAND = 0u, GRASS = 1u, DIRT = 2u, ROCK = 3u, SNOW = 4u, LAYERS = 5u;

struct Surface
{
    vec3  albedo;
    vec3  normal;    // world space
    float roughness;
    float ao;
    float height;    // used only for height blending
};

float Hash12(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }

float ValueNoise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(Hash12(i), Hash12(i + vec2(1, 0)), u.x),
               mix(Hash12(i + vec2(0, 1)), Hash12(i + vec2(1, 1)), u.x), u.y);
}

// which layers belong here: one weight per layer from altitude, slope and noise
void TerrainWeights(vec3 p, vec3 geoN, out float w[5])
{
    float h = clamp(p.y / TERRAIN_MAX_HEIGHT, 0.0, 1.0); // 0 = valley floor, 1 = peak
    float n = ValueNoise(p.xz * 0.01) * 0.66 + ValueNoise(p.xz * 0.05) * 0.34;
    h += (n - 0.5) * 0.08;                               // wobble band edges
    float slope = 1.0 - geoN.y;                          // same measure as placement

    float rock = max(smoothstep(0.25, 0.45, slope),      // cliffs at any height
                     smoothstep(0.45, 0.60, h));         // bare rock high up
    float soft = 1.0 - rock;                             // what's left for the soft layers

    w[SAND]  = (1.0 - smoothstep(0.02, 0.06, h)) * soft;
    w[GRASS] = smoothstep(0.02, 0.06, h) * (1.0 - smoothstep(0.30, 0.40, h)) * soft;
    w[DIRT]  = smoothstep(0.30, 0.40, h) * soft;
    w[ROCK]  = rock;

    // snow high up, only where flat enough to settle
    float snow = smoothstep(0.70, 0.78, h) * (1.0 - smoothstep(0.35, 0.55, slope));
    for (uint i = 0u; i < 4u; ++i) w[i] *= 1.0 - snow;
    w[SNOW] = snow;
}

// explicit gradients: layers are skipped per pixel, so implicit derivatives would be unreliable
vec4 SampleGrad(uint tex, vec2 uv, vec2 gx, vec2 gy)
{
    return textureGrad(textures[nonuniformEXT(tex)], uv, gx, gy);
}

// ---- anti-tiling (Inigo Quilez's "texture repetition", offset variant) ----
// Each region of the ground reads the texture at a different random offset; a low-frequency
// noise picks the offset and cross-fades between neighbouring choices. Offsets only shift the
// texture (no rotation), so normal maps stay valid. Costs two lookups instead of one.
struct Proj
{
    vec2  uv, gx, gy; // projected uv and its screen-space gradients
    vec2  offA, offB; // the two random offsets being blended
    float t;          // blend between them
};

Proj MakeProj(vec2 uv, vec2 gx, vec2 gy)
{
    Proj P;
    P.uv = mod(uv, 256.0); // wrap: world-space uvs reach the thousands over 30 km, where float precision
                           // is coarser than a texel. 256 is a whole number of repeats, so no seam.
    P.gx = gx; P.gy = gy;

    float k = ValueNoise(uv * ANTI_TILE_SCALE) * 8.0; // 8 offset choices, changing slowly across the ground
    float i = floor(k);
    P.offA = sin(vec2(3.0, 7.0) * i);                 // pseudo-random offset per choice
    P.offB = sin(vec2(3.0, 7.0) * (i + 1.0));
    P.t    = smoothstep(0.2, 0.8, fract(k));          // narrow cross-fade: less ghosting
    return P;
}

vec4 Fetch(uint tex, Proj P)
{
    return mix(SampleGrad(tex, P.uv + P.offA, P.gx, P.gy),
               SampleGrad(tex, P.uv + P.offB, P.gx, P.gy), P.t);
}

// roughness / ao / height from the layer's 3rd texture (ARM or roughness-only)
void UnpackLayer(TerrainLayer L, vec3 albedo, vec3 t, out float rough, out float ao, out float height)
{
    if ((L.packing & LAYER_ROUGH_ONLY) != 0u)
    {
        rough  = t.r;                                       // grayscale: any channel
        ao     = 1.0;                                       // no AO available
        height = dot(albedo, vec3(0.2126, 0.7152, 0.0722)); // brightness as the height stand-in
    }
    else
    {
        rough  = t.g;                                       // ARM: R = AO, G = roughness
        ao     = t.r;
        height = t.r;                                       // AO doubles as a height proxy
    }
}

vec2 DecodeNormal(TerrainLayer L, vec4 n)
{
    vec2 xy = n.xy * 2.0 - 1.0;
    if ((L.packing & LAYER_NORMAL_DX) != 0u) xy.y = -xy.y;  // DirectX: green points the other way
    return xy * NORMAL_STRENGTH;
}

// flat layers: projected straight down (world xz)
Surface SampleTop(TerrainLayer L, vec3 p, vec3 N, vec3 dx, vec3 dy)
{
    float t = 1.0 / L.tiling;
    Proj  P = MakeProj(p.xz * t, dx.xz * t, dy.xz * t); // one offset choice shared by all three maps

    Surface s;
    s.albedo = Fetch(L.albedo, P).rgb;
    vec3 tex = Fetch(L.arm,    P).rgb;
    vec2 tn  = DecodeNormal(L, Fetch(L.normal, P));
    s.normal = normalize(vec3(tn.x + N.x, N.y, tn.y + N.z)); // tangent bumps added onto the terrain normal
    UnpackLayer(L, s.albedo, tex, s.roughness, s.ao, s.height);
    return s;
}

// rock: projected along all three axes, weighted by how much the surface faces each one
Surface SampleTriplanar(TerrainLayer L, vec3 p, vec3 N, vec3 dx, vec3 dy)
{
    vec3 bw = pow(abs(N), vec3(4.0));
    bw /= bw.x + bw.y + bw.z;
    float t = 1.0 / L.tiling;

    Proj PX = MakeProj(p.zy * t, dx.zy * t, dy.zy * t);
    Proj PY = MakeProj(p.xz * t, dx.xz * t, dy.xz * t);
    Proj PZ = MakeProj(p.xy * t, dx.xy * t, dy.xy * t);

    Surface s;
    s.albedo = Fetch(L.albedo, PX).rgb * bw.x
             + Fetch(L.albedo, PY).rgb * bw.y
             + Fetch(L.albedo, PZ).rgb * bw.z;

    vec3 tex = Fetch(L.arm, PX).rgb * bw.x
             + Fetch(L.arm, PY).rgb * bw.y
             + Fetch(L.arm, PZ).rgb * bw.z;

    vec2 nX = DecodeNormal(L, Fetch(L.normal, PX));
    vec2 nY = DecodeNormal(L, Fetch(L.normal, PY));
    vec2 nZ = DecodeNormal(L, Fetch(L.normal, PZ));

    // each projection's bumps added to the normal in that projection's plane, then swizzled back to world
    vec3 tX = vec3(nX + N.zy, N.x);
    vec3 tY = vec3(nY + N.xz, N.y);
    vec3 tZ = vec3(nZ + N.xy, N.z);
    s.normal = normalize(tX.zyx * bw.x + tY.xzy * bw.y + tZ.xyz * bw.z);

    UnpackLayer(L, s.albedo, tex, s.roughness, s.ao, s.height);
    return s;
}

Surface SampleTerrain(vec3 p, vec3 geoN)
{
    vec3 dx = dFdx(p), dy = dFdy(p); // taken once, outside any per-pixel branch

    float w[5];
    TerrainWeights(p, geoN, w);

    // sample only the layers that contribute here
    Surface s[5];
    float ma = 0.0;
    for (uint i = 0u; i < LAYERS; ++i)
    {
        if (w[i] < 0.01) { w[i] = 0.0; continue; }

        TerrainLayer L = pc.terrain.l[i];
        if (i == ROCK) s[i] = SampleTriplanar(L, p, geoN, dx, dy);
        else           s[i] = SampleTop(L, p, geoN, dx, dy);

        ma = max(ma, s[i].height + w[i]);
    }

    // height blend: near a transition, the locally taller layer wins
    float b[5];
    float total = 0.0;
    for (uint i = 0u; i < LAYERS; ++i)
    {
        b[i] = (w[i] > 0.0) ? max(s[i].height + w[i] - ma + BLEND_DEPTH, 0.0) : 0.0;
        total += b[i];
    }

    Surface o = Surface(vec3(0.0), vec3(0.0), 0.0, 0.0, 0.0);
    for (uint i = 0u; i < LAYERS; ++i)
    {
        if (b[i] == 0.0) continue;
        float k = b[i] / total;
        o.albedo    += s[i].albedo    * k;
        o.normal    += s[i].normal    * k;
        o.roughness += s[i].roughness * k;
        o.ao        += s[i].ao        * k;
    }
    o.normal = normalize(o.normal);

    // large-scale brightness variation: hides texture repetition from a distance
    o.albedo *= mix(0.8, 1.2, ValueNoise(p.xz * 0.004));
    return o;
}

// ============================================================================
// lighting
// ============================================================================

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

// Fresnel for ambient light: rough surfaces get less of the bright rim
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
    vec3 ndc  = clip.xyz / clip.w;
    vec2 uv   = ndc.xy * 0.5 + 0.5;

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

// Specular anti-aliasing (Tokuyoshi & Kaplanyan; Filament's "normal filtering"): where the normal
// changes quickly across a pixel (bumpy normal maps, distant detail), widen the highlight so tiny
// sun reflections don't flicker or blow out to white
float SpecularAntiAlias(vec3 N, float roughness)
{
    vec3  du       = dFdx(N), dv = dFdy(N);
    float variance = 0.25 * (dot(du, du) + dot(dv, dv));
    float kernel   = min(2.0 * variance, 0.18);
    float a        = roughness * roughness;                 // perceptual -> GGX alpha
    return sqrt(sqrt(clamp(a * a + kernel, 0.0, 1.0)));     // back to perceptual
}

// ============================================================================
// main
// ============================================================================

// 0 = off, 1 = albedo, 2 = normal, 3 = roughness, 4 = ao,
// 5 = terrain layer weights (sand yellow, grass green, dirt blue, rock red, snow white)
const int DEBUG_VIEW = 0;

void main()
{
    GPUMaterial material = pc.materials.m[inMaterial];
    vec3 geoN = normalize(inNormal); // geometric normal: used for slope, shadow offset

    vec4  baseColor = vec4(1.0);
    float roughness = 1.0;
    float metallic  = 0.0;
    float ao        = 1.0;
    vec3  N         = geoN;

    if ((material.flags & MATERIAL_TERRAIN) != 0u)
    {
        // terrain: layered textures, height-blended
        Surface t = SampleTerrain(inWorldPos, geoN);
        baseColor = vec4(t.albedo, 1.0);
        roughness = max(t.roughness, 0.3); // natural ground is never mirror-like
        ao        = t.ao;
        N         = t.normal;

        if (DEBUG_VIEW == 5)
        {
            float w[5];
            TerrainWeights(inWorldPos, geoN, w);
            outColor = vec4(w[SAND] * vec3(1, 1, 0) + w[GRASS] * vec3(0, 1, 0) + w[DIRT] * vec3(0, 0, 1)
                          + w[ROCK] * vec3(1, 0, 0) + w[SNOW] * vec3(1), 1.0);
            return;
        }
    }
    else
    {
        // regular meshes: material textures through the mesh's own uvs
        if (material.diffuseTexture != NO_TEXTURE)
        {
            baseColor = SampleTexture(material.diffuseTexture, inUv);
            if (baseColor.a < 0.5) discard; // alpha cutout: grass blades, leaves
        }

        if (material.roughnessTexture != NO_TEXTURE)
        {
            vec3 mr = SampleTexture(material.roughnessTexture, inUv).rgb;
            roughness = mr.g;
            metallic  = mr.b;
        }

        if (material.normalTexture != NO_TEXTURE)
        {
            vec3 tangentNormal = SampleTexture(material.normalTexture, inUv).xyz * 2.0 - 1.0; // [0,1] -> [-1,1]

            // re-orthogonalize
            vec3 T = normalize(inTangent.xyz - N * dot(N, inTangent.xyz));
            vec3 B = cross(N, T) * inTangent.w; // w restores handedness for mirrored UVs
            N = normalize(mat3(T, B, N) * tangentNormal);
        }
    }

    roughness = max(SpecularAntiAlias(N, roughness), 0.04);

    // debug views: show one input directly, skipping lighting
    if (DEBUG_VIEW == 1) { outColor = vec4(baseColor.rgb, 1.0);  return; }
    if (DEBUG_VIEW == 2) { outColor = vec4(N * 0.5 + 0.5, 1.0); return; }
    if (DEBUG_VIEW == 3) { outColor = vec4(vec3(roughness), 1.0); return; }
    if (DEBUG_VIEW == 4) { outColor = vec4(vec3(ao), 1.0);        return; }

    vec3 V  = normalize(pc.frame.cameraPos - inWorldPos);
    vec3 F0 = mix(vec3(0.04), baseColor.rgb, metallic); // dielectrics 4%, metals tint by base color

    vec3 Lo = vec3(0.0);

    // (removed: 6 placeholder point lights at (0, 0..5, 0). With inverse-square falloff they blew
    //  everything near the world origin out to white. Bring lights back with a proper light buffer.)

    // directional sun (shadowed)
    {
        vec3 L = -normalize(pc.frame.sunDir);
        float shadow = SunShadow(inWorldPos, geoN, L);

        // micro-shadowing (Chan, "Material Advances in Call of Duty: WWII"): AO also blocks direct
        // light in crevices facing away from the sun, which is what makes texture detail read as depth
        float NdotL = abs(dot(N, L));
        shadow *= clamp(NdotL + 2.0 * ao * ao - 1.0, 0.0, 1.0);
        Lo += shadow * CalculateLight(N, V, L, pc.frame.sunColor, baseColor.rgb, roughness, metallic, F0);
    }

    // environment mapping
    float NdotV = max(dot(N, V), 1e-4);
    vec3  R     = reflect(-V, N);

    vec3 F     = FresnelSchlickRoughness(NdotV, F0, roughness);
    vec3 kdIBL = (vec3(1.0) - F) * (1.0 - metallic);

    vec3 irradiance = SampleEnvironment(N, max(pc.frame.envMaxLod - 1.0, 0.0));
    vec3 diffuseIBL = kdIBL * irradiance * baseColor.rgb;

    vec3 prefiltered = min(SampleEnvironment(R, roughness * pc.frame.envMaxLod), vec3(64.0)); // the sun in the HDR is huge: clamp fireflies
    vec2 envBRDF     = EnvBRDFApprox(roughness, NdotV);
    vec3 specularIBL = prefiltered * (F0 * envBRDF.x + envBRDF.y);

    // ambient light is blocked in crevices; direct sun is handled by the shadow map
    vec3 color = (diffuseIBL + specularIBL) * ao + Lo;

    // tonemapping
    color = ToneMapACES(color * pc.frame.exposure);

    outColor = vec4(color, baseColor.a);
}