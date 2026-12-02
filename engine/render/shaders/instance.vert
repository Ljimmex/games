#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 color;
layout(location=4) in mat4 model;
layout(location=8) in vec4 tint;
layout(location=0) out vec3 base;
layout(location=1) out vec3 world;
layout(location=2) out vec3 surfaceNormal;
layout(location=3) out float grooming;
void main() {
    world = (model * vec4(position,1)).xyz;
    surfaceNormal = transpose(inverse(mat3(model))) * normal;
    base = color * tint.rgb;
    grooming = 0;
    gl_Position = frame.mvp * vec4(world,1);
}
