#version 450
layout(binding = 0) uniform Transform { mat4 mvp; };
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec3 albedo;
layout(location = 3) in vec2 uv;
layout(location = 4) in mat4 instance_transform;
layout(location = 8) in vec4 instance_tint;
layout(location = 9) in vec4 atlas_rect;
layout(location = 0) out vec3 color;
layout(location = 1) out vec2 atlas_uv;
void main() {
    gl_Position = mvp * instance_transform * vec4(position, 1);
    vec3 world_normal = normalize(transpose(inverse(mat3(instance_transform))) * normal);
    float light = 0.35 + 0.65 * max(dot(world_normal, normalize(vec3(-0.45, 1, 0.55))), 0);
    color = light * albedo * instance_tint.rgb;
    atlas_uv = atlas_rect.xy + clamp(uv, vec2(0), vec2(0.9999)) * atlas_rect.zw;
}
