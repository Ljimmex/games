#version 450
layout(binding = 1) uniform sampler2D material_atlas;
layout(location = 0) in vec3 color;
layout(location = 1) in vec2 atlas_uv;
layout(location = 0) out vec4 outColor;
void main() {
    outColor = vec4(color * texture(material_atlas, atlas_uv).rgb, 1);
}
