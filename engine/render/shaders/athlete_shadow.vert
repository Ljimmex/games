#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "athlete_skin.glsl"
layout(location=0) in vec3 position;
void main() {
    gl_Position = frame.lightVP * skinTransform() * vec4(position,1);
}
