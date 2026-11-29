#include "ski_sim/hill/mesh_data.hpp"
#include <catch2/catch_test_macros.hpp>
#include <glm/geometric.hpp>
#include <cmath>

using namespace ski::sim::hill;

TEST_CASE("Hill strips follow the profile with upward triangles and independent boundaries", "[hill-mesh]") {
    const auto definition = load_hill(SKI_TEST_HILL);
    const HillProfile profile(definition);
    for (double step : {0.25, 0.5, 1.0}) {
        const auto mesh = tessellate(profile, step);
        std::uint32_t first_vertex = 0, first_index = 0;
        for (const auto range : mesh.surfaces) {
            REQUIRE(range.first == first_index);
            REQUIRE(range.count > 0);
            REQUIRE(range.count % 6 == 0);
            const auto end_vertex = first_vertex + 2 * (1 + range.count / 6);
            for (auto i = range.first; i < range.first + range.count; i += 3) {
                for (unsigned j = 0; j < 3; ++j) {
                    REQUIRE(mesh.indices[i+j] >= first_vertex);
                    REQUIRE(mesh.indices[i+j] < end_vertex);
                }
                const auto a = mesh.vertices.at(mesh.indices[i]).position;
                const auto b = mesh.vertices.at(mesh.indices[i+1]).position;
                const auto c = mesh.vertices.at(mesh.indices[i+2]).position;
                REQUIRE(glm::cross(b-a, c-a).y > 0.f);
            }
            for (auto i = first_vertex; i < end_vertex; i += 2) {
                const auto& a = mesh.vertices.at(i);
                const auto& b = mesh.vertices.at(i+1);
                REQUIRE(a.position.z == -b.position.z);
                REQUIRE(a.uv.x == 0.f);
                REQUIRE(b.uv.x == 1.f);
                REQUIRE(std::abs(glm::length(a.normal) - 1.f) < 1e-5f);
                REQUIRE(a.normal.y > 0.f);
                if (i > first_vertex)
                    REQUIRE(a.position.x - mesh.vertices[i-2].position.x <= step + 1e-5);
            }
            first_vertex = end_vertex;
            first_index += range.count;
        }
        REQUIRE(first_vertex == mesh.vertices.size());
        REQUIRE(first_index == mesh.indices.size());
        const auto boundary = [&](Surface surface, bool end) {
            const auto r = mesh.surfaces[static_cast<std::size_t>(surface)];
            return mesh.vertices[mesh.indices[end ? r.first + r.count - 1 : r.first + 1]].position;
        };
        REQUIRE(boundary(Surface::Inrun, true) == boundary(Surface::Takeoff, false));
        REQUIRE(boundary(Surface::Takeoff, true).y > boundary(Surface::Landing, false).y);
        REQUIRE(boundary(Surface::Landing, true) == boundary(Surface::Outrun, false));
    }
    REQUIRE_THROWS_AS(tessellate(profile, 0), std::invalid_argument);
    REQUIRE_THROWS_AS(tessellate(profile, 1.1), std::invalid_argument);
}
