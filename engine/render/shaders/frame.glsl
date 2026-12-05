layout(set=0, binding=0, std140) uniform Frame {
    mat4 mvp;
    mat4 inverseVP;
    mat4 lightVP;
    vec4 camera;
    vec4 sun;
    mat4 bones[14];
    vec4 athleteCue;
} frame;
