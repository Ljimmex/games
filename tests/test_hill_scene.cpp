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

TEST_CASE("Hill scenery is reproducible and its seed only moves instances", "[hill-scene]") {
    using namespace ski::sim::hill;
    const auto definition = load_hill(SKI_TEST_HILL);
    const HillProfile profile(definition);
    const auto surface = tessellate(profile);
    const auto scene = ski::scene::build_hill_scene(definition, profile, 2027);
    const auto repeat = ski::scene::build_hill_scene(definition, profile, 2027);
    const auto other = ski::scene::build_hill_scene(definition, profile, 17);
    REQUIRE(scene.terrain.vertices.size() > surface.vertices.size());
    REQUIRE(same_mesh(scene.terrain, repeat.terrain));
    REQUIRE(same_mesh(scene.terrain, other.terrain));
    REQUIRE(scene.markings.size() == repeat.markings.size());
    REQUIRE(scene.instance_batches.size() == 1);
    REQUIRE(scene.instance_batches.front().instances.size() > 1);
    REQUIRE(same_mesh(scene.instance_batches.front().mesh, repeat.instance_batches.front().mesh));
    for (std::size_t i = 0; i < scene.markings.size(); ++i) {
        REQUIRE(same_mesh(scene.markings[i], repeat.markings[i]));
        REQUIRE(same_mesh(scene.markings[i], other.markings[i]));
    }
    for (std::size_t i = 0; i < scene.instance_batches.front().instances.size(); ++i) {
        const auto& a = scene.instance_batches.front().instances[i];
        const auto& b = repeat.instance_batches.front().instances[i];
        const auto& c = other.instance_batches.front().instances[i];
        REQUIRE(a.material == b.material);
        REQUIRE(a.transform == b.transform);
        REQUIRE_FALSE(a.transform == c.transform);
    }
    REQUIRE(std::equal(scene.terrain.vertices.begin(),
                       scene.terrain.vertices.begin() + surface.vertices.size(),
                       surface.vertices.begin(), [](const auto& a, const auto& b) {
                           return a.position == b.position && a.normal == b.normal && a.uv == b.uv;
                       }));
    REQUIRE(*std::max_element(scene.terrain.indices.begin(), scene.terrain.indices.end()) <
            scene.terrain.vertices.size());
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

TEST_CASE("Instance draw count depends on materials rather than instance population", "[vk07]") {
    const auto definition = ski::sim::hill::load_hill(SKI_TEST_HILL);
    const ski::sim::hill::HillProfile profile(definition);
    auto scene = ski::scene::build_hill_scene(definition, profile, 2027);
    auto& instances = scene.instance_batches.front().instances;
    for (auto& instance : instances) instance.material = 0;
    const auto one = instances.front();
    instances.assign(1, one);
    const auto one_draw = ski::render::plan_instance_draws(scene);
    const auto one_calls = ski::render::scene_draw_call_count(scene);
    instances.assign(1000, one);
    const auto thousand_draws = ski::render::plan_instance_draws(scene);
    REQUIRE(one_draw.size() == 1);
    REQUIRE(thousand_draws.size() == one_draw.size());
    REQUIRE(thousand_draws.front().instance_count == 1000);
    REQUIRE(ski::render::scene_draw_call_count(scene) == one_calls);
}

TEST_CASE("Material batches use contiguous instance ranges across shared meshes", "[vk07]") {
    ski::render::SceneData scene;
    scene.materials.resize(2);
    ski::render::InstanceBatch batch;
    batch.mesh.vertices.resize(3);
    batch.mesh.indices = {0, 1, 2};
    batch.instances.resize(3);
    batch.instances[0].material = batch.instances[2].material = 1;
    scene.instance_batches = {batch, {}, batch};

    const auto draws = ski::render::plan_instance_draws(scene);
    REQUIRE(draws.size() == 4);
    for (std::size_t i = 0; i < draws.size(); ++i) {
        CHECK(draws[i].batch == (i < 2 ? 0u : 2u));
        CHECK(draws[i].material == i % 2);
        CHECK(draws[i].instance_count == 1 + i % 2);
    }
    CHECK(draws[0].first_instance == 0);
    CHECK(draws[1].first_instance == 1);
    CHECK(draws[2].first_instance == 3);
    CHECK(draws[3].first_instance == 4);
    scene.instance_batches[0].instances[0].material = 2;
    REQUIRE_THROWS_AS(ski::render::plan_instance_draws(scene), std::out_of_range);
}

TEST_CASE("Reference hills draw the fall line only when its position is known", "[hill-06]") {
    using namespace ski::sim::hill;
    auto def = load_hill(SKI_TEST_HILL);
    const HillProfile profile(def);
    const auto demo = ski::scene::build_hill_scene(def, profile, 17);
    def.reference.emplace();
    const auto unknown = ski::scene::build_hill_scene(def, profile, 17);
    REQUIRE(unknown.markings.size() + 1 == demo.markings.size());

    const double x = profile.outrun().min_x() + 1;
    def.reference->fallLineX = x;
    const auto known = ski::scene::build_hill_scene(def, profile, 17);
    REQUIRE(known.markings.size() == demo.markings.size());
    for (const auto& vertex : known.markings.back().vertices)
        REQUIRE(std::abs(vertex.position.x - x) <= .301);
}
