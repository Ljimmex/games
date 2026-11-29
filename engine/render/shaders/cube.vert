#version 450
layout(binding = 0) uniform Transform { mat4 mvp; };
layout(location = 0) in vec3 position;
layout(location = 0) out vec3 color;
void main() {
    gl_Position = mvp * vec4(position, 1);
    color = position * 0.4 + 0.55;
}
