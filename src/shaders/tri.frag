#version 460
#extension GL_EXT_nonuniform_qualifier : require

layout(set = 0, binding = 1) uniform sampler2D textures[];

layout(push_constant) uniform PushConstants
{
    uint textureIndex;
    uint transformIndex;
} pc;

layout(location = 0) in vec3 inNormal;
layout (location = 1) in vec2 inUv;
layout (location = 2) in vec3 inColor;

layout (location = 0) out vec4 outColor; // fragment output is user declared

void main()
{
    vec4 texColor = texture(textures[nonuniformEXT(pc.textureIndex)], inUv);

    outColor = vec4(texColor.rgb * inColor, 1.0);
}
