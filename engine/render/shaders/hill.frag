#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
layout(location=0) in vec3 base;
layout(location=1) in vec3 world;
layout(location=2) in vec3 surfaceNormal;
layout(location=3) in float grooming;
layout(binding=1) uniform sampler2D detailMap;
layout(binding=2) uniform sampler2DShadow shadowMap;
layout(location=0) out vec4 result;
float sunlight(vec3 p) {
    vec3 clip = (frame.lightVP*vec4(p,1.)).xyz;
    vec2 uv=clip.xy*.5+.5;
    float edge=max(abs(clip.x),abs(clip.y));
    if (edge>=1. || clip.z<=0. || clip.z>=1.) return 1.;
    vec2 texel=1./vec2(textureSize(shadowMap,0));
    float light=0.;
    for(int y=-1;y<=1;++y)
        for(int x=-1;x<=1;++x)
            light+=texture(shadowMap,vec3(uv+vec2(x,y)*texel,clip.z-.00004));
    return mix(light/9.,1.,smoothstep(.88,1.,edge));
}
void main() {
    vec3 n = normalize(surfaceNormal);
    vec3 tangent = normalize(cross(abs(n.z)<0.85 ? vec3(0,0,1) : vec3(0,1,0),n));
    vec3 bitangent = cross(n,tangent);
    // Fixed world axes avoid rotating texture coordinates across curved ground.
    vec2 uv = abs(n.y)>.55 ? world.xz : (abs(n.z)>.55 ? world.xy : world.zy);
    vec4 detail = texture(detailMap, uv*.58);
    float broad = texture(detailMap, uv*.036).b;
    n = normalize(n + (detail.r-.5)*tangent*.6 + (detail.g-.5)*bitangent*.6);
    vec3 l = frame.sun.xyz;
    vec3 view = normalize(frame.camera.xyz-world);
    float nl = max(dot(n,l),0.);
    float visibility = sunlight(world + n*.012);
    float roughness = mix(.84,.47,clamp(grooming,0.,1.));
    float specular = pow(max(dot(n,normalize(l+view)),0.),mix(100.,8.,roughness))*.10;
    vec3 ambient = mix(vec3(.16,.18,.20),vec3(.48,.58,.72),n.y*.5+.5);
    float relief = .87+.15*detail.b+.10*broad+grooming*.065*(detail.a-.5);
    vec3 lit = base * relief * (ambient + visibility * nl * vec3(1.13,1.01,.85))
             + visibility * nl * specular;
    lit = lit / (1. + .32*lit);
    float fog = 1.-exp(-.00175*length(frame.camera.xyz-world));
    result = vec4(mix(lit,vec3(.62,.72,.81),fog),1);
}
