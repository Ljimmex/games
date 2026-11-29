#version 450
layout(location = 0) in vec3 color;
layout(location = 0) out vec4 outColor;
layout(push_constant) uniform Material { uint surface; };
const vec3 tint[4] = vec3[](vec3(0.53, 0.75, 0.87), vec3(0.76, 0.92, 1),
                            vec3(1), vec3(0.78, 0.88, 0.93));
void main() {
    outColor = vec4(color * tint[surface], 1);
}
