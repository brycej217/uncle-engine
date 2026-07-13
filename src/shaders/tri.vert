#version 460

layout (location = 0) in vec3 inPos; // input attributes to vertex shader from input assembler
layout (location = 1) in vec3 inColor;

layout (location = 0) out vec3 outColor;

layout (set = 0, binding = 0) uniform Uniform 
{
    mat4 invView;
    mat4 invProj;
};

void main()
{
    gl_Position = invProj * invView * vec4(inPos, 1.0);
    outColor = inColor;
}