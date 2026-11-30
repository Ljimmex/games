#include "ski_scene/hill_scene.hpp"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>

namespace {

bool same_vertex(const ski::sim::hill::MeshVertex& a, const ski::sim::hill::MeshVertex& b) {
    return a.position == b.position && a.normal == b.normal && a.uv == b.uv && a.color == b.color;
}

bool same_mesh(const ski::sim::hill::MeshData& a, const ski::sim::hill::MeshData& b) {
    return a.indices == b.indices && std::ranges::equal(a.vertices, b.vertices, same_vertex);
}

} // namespace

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
    REQUIRE(scene.terrain.vertices.size() > surface.vertices.size());
    REQUIRE(scene.terrain.indices == repeat.terrain.indices);
    REQUIRE(std::ranges::equal(scene.terrain.vertices, repeat.terrain.vertices, same));
    REQUIRE_FALSE(std::ranges::equal(scene.terrain.vertices, other.terrain.vertices, same));
    REQUIRE(std::equal(scene.terrain.vertices.begin(), scene.terrain.vertices.begin() + surface.vertices.size(),
                       other.terrain.vertices.begin(), same));
    REQUIRE(*std::max_element(scene.terrain.indices.begin(), scene.terrain.indices.end()) < scene.terrain.vertices.size());
}

TEST_CASE("Updating one marking leaves terrain and other strips unchanged", "[vk06]") {
    const auto definition = ski::sim::hill::load_hill(SKI_TEST_HILL);
    const ski::sim::hill::HillProfile profile(definition);
    auto scene = ski::scene::build_hill_scene(definition, profile, 2027);
    const auto terrain = scene.terrain;
    const auto other_strip = scene.markings.at(1);
    const auto draw_calls = ski::render::scene_draw_call_count(scene);
    auto edited = scene.markings.front();
    for (auto& vertex : edited.vertices) vertex.color = {1.f, 0.f, 0.f};
    scene.markings.front() = edited;
    REQUIRE(same_mesh(scene.terrain, terrain));
    REQUIRE(same_mesh(scene.markings.at(1), other_strip));
    REQUIRE(ski::render::scene_draw_call_count(scene) == draw_calls);
}
