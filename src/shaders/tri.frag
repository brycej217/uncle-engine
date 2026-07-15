#version 460

layout (location = 0) in vec3 inColor;
layout (location = 1) in vec2 inUv;

layout (location = 0) out vec4 outColor; // fragment output is user declared

layout(set = 0, binding = 1) uniform sampler2D albedo;

void main()
{
    vec4 texColor = texture(albedo, inUv);
    outColor = vec4(texColor.rgb * inColor, 1.0);
}