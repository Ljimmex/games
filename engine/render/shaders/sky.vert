#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
layout(location=0) out vec3 ray;
void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2) * 2. - 1.;
    vec4 farPoint = frame.inverseVP * vec4(p,1.,1.);
    ray = farPoint.xyz/farPoint.w - frame.camera.xyz;
    gl_Position = vec4(p,1.,1.);
}
