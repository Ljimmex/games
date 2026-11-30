#version 450
layout(binding = 0) uniform Transform { mat4 mvp; };
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec3 albedo;
layout(location = 0) out vec3 color;
void main() {
    gl_Position = mvp * vec4(position, 1);
    float light = 0.35 + 0.65 * max(dot(normal, normalize(vec3(-0.45, 1, 0.55))), 0);
    color = light * albedo;
}
