#pragma once

#include "ski_sim/hill/mesh_data.hpp"

#include <glm/geometric.hpp>

#include <cstdint>
#include <stdexcept>

namespace ski::scene::detail {

using V = glm::vec3;
using sim::hill::MeshData;

inline void face(MeshData& mesh, V a, V b, V c, V d, V color) {
    const auto cross = glm::cross(b - a, c - a);
    if (glm::dot(cross, cross) == 0) return;
    const auto normal = glm::normalize(cross);
    if (mesh.vertices.size() > UINT32_MAX - 4 || mesh.indices.size() > UINT32_MAX - 6)
        throw std::length_error("Hill scenery exceeds mesh limits");
    const auto index = static_cast<std::uint32_t>(mesh.vertices.size());
    for (const auto position : {a, b, c, d})
        mesh.vertices.push_back({position, normal, {}, color});
    mesh.indices.insert(mesh.indices.end(), {index, index + 1, index + 2,
                                             index, index + 2, index + 3});
}

inline void tri(MeshData& mesh, V a, V b, V c, V color) {
    const auto cross = glm::cross(b - a, c - a);
    if (glm::dot(cross, cross) == 0) return;
    const auto normal = glm::normalize(cross);
    if (mesh.vertices.size() > UINT32_MAX - 3 || mesh.indices.size() > UINT32_MAX - 3)
        throw std::length_error("Hill scenery exceeds mesh limits");
    const auto index = static_cast<std::uint32_t>(mesh.vertices.size());
    for (const auto position : {a, b, c})
        mesh.vertices.push_back({position, normal, {}, color});
    mesh.indices.insert(mesh.indices.end(), {index, index + 1, index + 2});
}

inline void box(MeshData& mesh, V base, V size, V color) {
    const V x{size.x, 0, 0}, y{0, size.y, 0}, z{0, 0, size.z};
    const V a = base - (x + z) * 0.5f;
    face(mesh, a + y, a + y + z, a + x + y + z, a + x + y, color);
    face(mesh, a + z, a + x + z, a + x + y + z, a + y + z, color);
    face(mesh, a + x, a, a + y, a + x + y, color);
    face(mesh, a, a + z, a + y + z, a + y, color);
    face(mesh, a + x + z, a + x, a + x + y, a + x + y + z, color);
    face(mesh, a, a + x, a + x + z, a + z, color);
}

inline V pt(const sim::hill::ProfilePoint& point, double y, double z) {
    return {point.x, point.y + y, z};
}

inline const sim::hill::HermiteSpline& ground(const sim::hill::HillProfile& profile, double x) {
    return x <= profile.landing().max_x() ? profile.landing() : profile.outrun();
}

} // namespace ski::scene::detail
