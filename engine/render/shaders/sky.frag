#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
layout(binding=1) uniform sampler2D detailMap;
layout(location=0) in vec3 ray;
layout(location=0) out vec4 result;
void main() {
    vec3 dir = normalize(ray);
    float h = max(dir.y,0.);
    vec3 sky = mix(vec3(.62,.72,.81),vec3(.16,.35,.59),sqrt(h));
    vec2 uv = dir.xz / (h+.12);
    float cloud = texture(detailMap,uv*.067).b*.7 + texture(detailMap,uv*.153).b*.3;
    sky = mix(sky,vec3(.85,.87,.88),smoothstep(.42,.64,cloud)*smoothstep(0.,.16,h)*.8);
    sky += vec3(.34,.26,.16)*pow(max(dot(dir,frame.sun.xyz),0.),46.);
    result = vec4(sky,1.);
}
