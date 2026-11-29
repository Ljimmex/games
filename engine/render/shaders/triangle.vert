#version 450

// VK-04: no vertex buffer yet — the triangle is generated from gl_VertexIndex.
void main() {
    const vec2 positions[3] = vec2[](
        vec2( 0.0, -0.5),
        vec2( 0.5,  0.5),
        vec2(-0.5,  0.5)
    );
    gl_Position = vec4(positions[gl_VertexIndex], 0.0, 1.0);
}
