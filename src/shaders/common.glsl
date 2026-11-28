// common.glsl: GPU-side mirror of the C++ structs
#ifndef COMMON_GLSL
#define COMMON_GLSL

#extension GL_EXT_buffer_reference        : require
#extension GL_EXT_buffer_reference2       : require
#extension GL_EXT_scalar_block_layout     : require
#extension GL_EXT_nonuniform_qualifier    : require

const uint NO_TEXTURE       = 0xFFFFFFFFu; // material slot unused
const uint INVALID_MESH     = 0xFFFFFFFFu; // instance slot unused (skipped by culling)
const uint MAX_LODS         = 4u;
const uint MATERIAL_TERRAIN = 1u;          // GPUMaterial.flags

struct Vertex
{
    vec3 position;
    vec3 normal;
    vec4 tangent;
    vec2 uv;
    vec3 color;
};

layout(buffer_reference, scalar) readonly buffer Vertices { Vertex v[]; };
layout(buffer_reference, scalar) readonly buffer Indices  { uint   i[]; }; // unused: global index buffer is bound

struct GPUMesh
{
    Vertices vertexBuffer;            // 64-bit device address
    Indices  indexBuffer;             // unused for drawing
    vec3     boundsCenter;
    float    boundsRadius;            // 0 = never cull
    uint     lodFirstIndex[MAX_LODS]; // offset of each level in the global index buffer
    uint     lodIndexCount[MAX_LODS];
    float    lodError[MAX_LODS];      // unused with distance-based LOD
    uint     lodCount;
    uint     _pad;
};

struct GPUMaterial
{
    uint diffuseTexture;
    uint normalTexture;
    uint roughnessTexture;
    uint flags;
};

struct GPUInstance
{
    mat4 transform;
    uint mesh;
    uint material;
    uint _pad0;
    uint _pad1;
};

// terrain texture layers
const uint LAYER_ROUGH_ONLY = 1u; // 3rd texture is a roughness map, not ARM
const uint LAYER_NORMAL_DX  = 2u; // normal map uses DirectX green channel

struct TerrainLayer
{
    uint  albedo;
    uint  normal;
    uint  arm;      // ARM (AO/rough/metal) or roughness-only, see packing
    uint  packing;  // LAYER_* bits
    float tiling;   // metres per texture repeat
};

layout(buffer_reference, scalar) readonly buffer Meshes        { GPUMesh      m[]; };
layout(buffer_reference, scalar) readonly buffer Materials     { GPUMaterial  m[]; };
layout(buffer_reference, scalar) readonly buffer Instances     { GPUInstance  i[]; };
layout(buffer_reference, scalar) readonly buffer Visible       { uint         i[]; };
layout(buffer_reference, scalar) readonly buffer TerrainLayers { TerrainLayer l[]; };

layout(buffer_reference, scalar) readonly buffer Frame
{
    mat4  view;
    mat4  proj;
    vec3  cameraPos;
    float time;
    uint  envTexture;         // bindless index of the HDR environment map
    float envMaxLod;          // mipLevels - 1 of that texture
    float envIntensity;       // scales all environment lighting
    float exposure;
    mat4  lightViewProj;
    vec3  sunDir;
    float shadowNormalOffset; // world units to push the lookup along the normal
    vec3  sunColor;           // radiance, intensity pre-multiplied
    float shadowTexelSize;    // 1 / shadow map resolution
};

// graphics-only bindings
#ifndef COMMON_STRUCTS_ONLY

layout(push_constant, scalar) uniform PushConstants
{
    Meshes        meshes;
    Materials     materials;
    Instances     instances;
    Frame         frame;
    Visible       visible;   // per-frame list of visible instance ids, grouped by (mesh, lod)
    TerrainLayers terrain;
} pc;

layout(set = 0, binding = 0) uniform sampler2D textures[];
layout(set = 0, binding = 1) uniform sampler2DShadow shadowMap;

const float ENV_PI = 3.14159265359;

// world direction to equirectangular uv (u around the horizon, v from top to bottom)
vec2 DirToEquirect(vec3 d)
{
    return vec2(atan(d.z, d.x) / (2.0 * ENV_PI) + 0.5,
                acos(clamp(d.y, -1.0, 1.0)) / ENV_PI);
}

// explicit lod
vec3 SampleEnvironment(vec3 dir, float lod)
{
    vec2 uv = DirToEquirect(normalize(dir));
    return textureLod(textures[nonuniformEXT(pc.frame.envTexture)], uv, lod).rgb * pc.frame.envIntensity;
}

// ACES filmic fit
vec3 ToneMapACES(vec3 x)
{
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

#endif // COMMON_STRUCTS_ONLY

#endif // COMMON_GLSL