#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) in  vec3 inDir;
layout(location = 0) out vec4 outColor;

void main()
{
    vec3 color = SampleEnvironment(inDir, 0.0); // sharpest mip for the background
    outColor   = vec4(ToneMapACES(color * pc.frame.exposure), 1.0);
}
