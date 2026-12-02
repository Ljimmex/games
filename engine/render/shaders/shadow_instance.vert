#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
layout(location=0) in vec3 position;
layout(location=4) in mat4 model;
void main() { gl_Position = frame.lightVP * model * vec4(position,1); }
