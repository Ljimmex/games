#version 450
layout(binding = 0) uniform Transform { mat4 mvp; };
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 uv;
layout(location = 0) out vec3 color;
void main() {
    gl_Position = mvp * vec4(position, 1);
    float light = 0.35 + 0.65 * max(dot(normal, normalize(vec3(-0.7, 1, 0.3))), 0);
    color = light * mix(vec3(0.62, 0.79, 0.94), vec3(0.94, 0.98, 1), uv.x);
}
