#include "ski_scene/hill_scene.hpp"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>

TEST_CASE("Hill scenery is reproducible and its seed only moves scenery", "[hill-scene]") {
    using namespace ski::sim::hill;
    const auto definition = load_hill(SKI_TEST_HILL);
    const HillProfile profile(definition);
    const auto surface = tessellate(profile);
    const auto scene = ski::scene::build_hill_scene(definition, profile, 2027);
    const auto repeat = ski::scene::build_hill_scene(definition, profile, 2027);
    const auto other = ski::scene::build_hill_scene(definition, profile, 17);
    const auto same = [](const MeshVertex& a, const MeshVertex& b) {
        return a.position == b.position && a.normal == b.normal && a.uv == b.uv && a.color == b.color;
    };
    REQUIRE(scene.vertices.size() > surface.vertices.size());
    REQUIRE(scene.indices == repeat.indices);
    REQUIRE(std::ranges::equal(scene.vertices, repeat.vertices, same));
    REQUIRE_FALSE(std::ranges::equal(scene.vertices, other.vertices, same));
    REQUIRE(std::equal(scene.vertices.begin(), scene.vertices.begin() + surface.vertices.size(),
                       other.vertices.begin(), same));
    REQUIRE(*std::max_element(scene.indices.begin(), scene.indices.end()) < scene.vertices.size());
}
