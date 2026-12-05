#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "athlete_skin.glsl"
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 color;
layout(location=0) out vec3 base;
layout(location=1) out vec3 world;
layout(location=2) out vec3 surfaceNormal;
layout(location=3) out float grooming;
void main() {
    mat4 skin = skinTransform();
    world = (skin * vec4(position,1)).xyz;
    surfaceNormal = mat3(skin) * normal;
    base = color;
    if (frame.athleteCue.x > .5 && (joints.x == 5u || joints.x == 11u))
        base = mix(base,vec3(.12,.85,.23),.75);
    grooming = 0.;
    gl_Position = frame.mvp * vec4(world,1);
}
