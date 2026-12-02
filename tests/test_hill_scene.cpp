#include "ski_scene/hill_scene.hpp"
#include "ski_scene/jumper.hpp"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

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
    const auto visible_meshes = [](const auto& scene) {
        return std::ranges::count_if(scene.markings, [](const auto& mesh) { return !mesh.indices.empty(); });
    };
    REQUIRE(unknown.markings.size() == demo.markings.size());
    REQUIRE(visible_meshes(unknown) + 1 == visible_meshes(demo));

    const double x = profile.outrun().min_x() + 1;
    def.reference->fallLineX = x;
    const ski::scene::HillLineManager lines(def, profile);
    const auto known = ski::scene::build_hill_scene(def, profile, lines, 17);
    REQUIRE(visible_meshes(known) == visible_meshes(demo));
    const auto fall_index = static_cast<std::size_t>(std::ranges::find_if(lines.descriptors(),
        [](const auto& line) { return line.owner == ski::scene::HillLineOwner::FallLine; }) -
        lines.descriptors().begin());
    for (const auto& vertex : known.markings.at(fall_index).vertices)
        REQUIRE(std::abs(vertex.position.x - x) <= .301);
}

TEST_CASE("Hill line descriptors preserve owners labels and metric positions", "[hill-08]") {
    const auto def = ski::sim::hill::load_hill(SKI_TEST_HILL);
    const ski::sim::hill::HillProfile profile(def);
    const ski::scene::HillLineManager lines(def, profile);
    const auto items = lines.render_all();
    REQUIRE(items.size() == lines.descriptors().size());
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& line = lines.descriptors()[i];
        if (line.owner == ski::scene::HillLineOwner::ConstructionPoint) {
            REQUIRE(line.label == "K");
            REQUIRE(items[i].resolved_x == def.measuredMarkers.front().x);
        }
        if (line.owner == ski::scene::HillLineOwner::HillSize) {
            REQUIRE(line.label == "HS");
            REQUIRE(items[i].resolved_x == def.measuredMarkers.back().x);
        }
    }
    REQUIRE(lines.descriptors()[lines.target_index()].label == "Target");
    REQUIRE(items[lines.target_index()].placement == ski::scene::HillLinePlacement::Hidden);
    REQUIRE(items[lines.target_index()].mesh.indices.empty());
}

TEST_CASE("Changing the target only rebuilds its own hill line geometry", "[hill-08]") {
    const auto def = ski::sim::hill::load_hill(SKI_TEST_HILL);
    const ski::sim::hill::HillProfile profile(def);
    ski::scene::HillLineManager lines(def, profile);
    const auto before = lines.render_all();
    const auto terrain = ski::sim::hill::tessellate(profile);
    const auto hit_before = profile.sweep_contact({55, 0, 0}, {55, -50, 0});
    lines.set_target_distance(def.k);
    const auto after = lines.render_all();
    const auto target_index = lines.target_index();
    for (std::size_t i = 0; i < before.size(); ++i)
        if (i != target_index) REQUIRE(same_mesh(before[i].mesh, after[i].mesh));
    REQUIRE(same_mesh(terrain, ski::sim::hill::tessellate(profile)));
    REQUIRE(after[target_index].placement == ski::scene::HillLinePlacement::Ok);
    REQUIRE(after[target_index].resolved_x == def.measuredMarkers.front().x);
    REQUIRE(after[target_index].overlap_count >= 2);
    REQUIRE(after[target_index].overlap_index + 1 == after[target_index].overlap_count);
    REQUIRE_FALSE(after[target_index].mesh.vertices.empty());
    const auto& vertex = after[target_index].mesh.vertices.front();
    REQUIRE(vertex.position.y - profile.sample_height(vertex.position.x) > .08f);
    const auto hit_after = profile.sweep_contact({55, 0, 0}, {55, -50, 0});
    REQUIRE(hit_before.has_value());
    REQUIRE(hit_after.has_value());
    REQUIRE(hit_after->fraction == hit_before->fraction);
    REQUIRE(hit_after->position == hit_before->position);
    REQUIRE(hit_after->normal == hit_before->normal);
}

TEST_CASE("Targets outside the course use warning markers instead of fake stripes", "[hill-08]") {
    const auto def = ski::sim::hill::load_hill(SKI_TEST_HILL);
    const ski::sim::hill::HillProfile profile(def);
    ski::scene::HillLineManager lines(def, profile);
    lines.set_target_distance(-1);
    auto target = lines.render_line(lines.target_index());
    REQUIRE(target.placement == ski::scene::HillLinePlacement::BeforeLanding);
    REQUIRE_FALSE(target.resolved_x.has_value());
    REQUIRE_FALSE(target.mesh.indices.empty());

    lines.set_target_distance(1'000'000);
    target = lines.render_line(lines.target_index());
    REQUIRE(target.placement == ski::scene::HillLinePlacement::AfterOutrun);
    REQUIRE_FALSE(target.resolved_x.has_value());
    REQUIRE_FALSE(target.mesh.indices.empty());

    lines.clear_target();
    target = lines.render_line(lines.target_index());
    REQUIRE(target.placement == ski::scene::HillLinePlacement::Hidden);
    REQUIRE(target.mesh.indices.empty());
}

TEST_CASE("Uncalibrated hill lines have an explicit placement", "[hill-08]") {
    auto def = ski::sim::hill::load_hill(SKI_TEST_HILL);
    def.measuredMarkers.clear();
    const ski::sim::hill::HillProfile profile(def);
    ski::scene::HillLineManager lines(def, profile);
    lines.set_target_distance(def.k);
    const auto target = lines.render_line(lines.target_index());
    REQUIRE(target.placement == ski::scene::HillLinePlacement::Uncalibrated);
    REQUIRE(target.mesh.indices.empty());
}

TEST_CASE("Environment profiles change scenery without changing sport identity", "[hill-09]") {
    auto def = ski::sim::hill::load_hill(SKI_TEST_HILL);
    const ski::sim::hill::HillProfile original_profile(def);
    const auto original = ski::scene::build_hill_scene(def, original_profile, 2027);
    REQUIRE(ski::scene::hill_scene_seed(def, 2027) == 2027);

    ski::sim::hill::EnvironmentProfile environment;
    environment.hillId = def.id;
    environment.revision = "visual-only.1";
    environment.units = "m";
    environment.seed = 17;
    environment.treePrefab = "tree.pine.snow.v1";
    environment.towerPrefab = "tower.judge.wood.v1";
    environment.standPrefab = "stand.wood.six-row.v1";
    def.environment = environment;
    REQUIRE_NOTHROW(validate(def));
    const ski::sim::hill::HillProfile styled_profile(def);
    REQUIRE(ski::scene::hill_scene_seed(def, 2027) == 17);
    const auto styled = ski::scene::build_hill_scene(def, styled_profile,
                                                      ski::scene::hill_scene_seed(def, 2027));
    REQUIRE(same_mesh(styled.terrain, original.terrain));
    REQUIRE(styled.markings.size() == original.markings.size());
    for (std::size_t i = 0; i < styled.markings.size(); ++i)
        REQUIRE(same_mesh(styled.markings[i], original.markings[i]));
    REQUIRE(styled.instance_batches.front().instances.front().transform !=
            original.instance_batches.front().instances.front().transform);
    REQUIRE(def.id == "test-hill");
    REQUIRE(def.homologationId == "fictional-test-only");
    REQUIRE(def.revision == "1");
    REQUIRE_FALSE(def.reference.has_value());
    for (const auto& marker : def.measuredMarkers) {
        REQUIRE(styled_profile.distance_at_contact(marker.x) ==
                original_profile.distance_at_contact(marker.x));
        REQUIRE(styled_profile.sample_height(marker.x) == original_profile.sample_height(marker.x));
        REQUIRE(styled_profile.sample_normal(marker.x) == original_profile.sample_normal(marker.x));
    }
}

TEST_CASE("Jumper rig attaches both skis and animates the legs from interpolated snapshots", "[phys-03]") {
    using namespace ski::sim::physics;
    JumpSimulation sim(ski::sim::hill::load_hill(SKI_TEST_HILL));
    ski::render::SceneData scene;
    const auto model = ski::scene::add_jumper(scene);
    const auto& mesh = scene.instance_batches[model.batch].mesh;
    REQUIRE(mesh.indices.size() % 3 == 0);
    for (const auto& vertex : mesh.vertices)
        REQUIRE(std::abs(glm::length(vertex.normal) - 1.f) < 1e-5f);
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        const auto a = mesh.vertices[mesh.indices[i]].position;
        const auto b = mesh.vertices[mesh.indices[i + 1]].position;
        const auto c = mesh.vertices[mesh.indices[i + 2]].position;
        REQUIRE(glm::length(glm::cross(b - a, c - a)) > 1e-8f);
    }
    const auto gate = ski::scene::pose_jumper(model, sim.snapshot(), false);
    const auto cue = ski::scene::pose_jumper(model, sim.snapshot(), true);
    REQUIRE(gate.size() == 21);
    REQUIRE(cue.front().material != gate.front().material);
    REQUIRE(cue.front().transform == gate.front().transform);
    for (int i = 0; i < 2000 && !sim.lip_speed_kmh(); ++i) {
        const auto lead = sim.estimated_time_to_lip();
        sim.advance_tick({.start = true, .takeoff = lead && *lead <= ideal_lead_seconds});
    }
    REQUIRE(sim.snapshot().pose.extension > .4);
    for (int i = 0; i < 20; ++i) sim.advance_tick({});
    REQUIRE(sim.snapshot().pose.skiSpread > .1);
    const auto pose = sim.interpolated(.5);
    const auto air = ski::scene::pose_jumper(model, pose, false);
    REQUIRE(air.size() == gate.size());
    // Each ski keeps its 2.45 m length while opening symmetrically in flight.
    // The capsule mesh spans two units along x, hence the factor of two.
    REQUIRE(std::abs(glm::length(glm::vec3(air.front().transform[0])) * 2.f - 2.45f) < .001f);
    REQUIRE(air.front().transform[0].z < 0);
    REQUIRE(air[8].transform[0].z > 0);
    const auto ski_centre = glm::vec3(air.front().transform[3]);
    REQUIRE(glm::length(ski_centre - glm::vec3(pose.position)) < .4f);
}

TEST_CASE("Telemark boots move apart around the measured midpoint", "[phys-05]") {
    using namespace ski::sim::physics;
    ski::render::SceneData scene;
    const auto model = ski::scene::add_jumper(scene);
    const JumpSnapshot snapshot{0, 0, JumpState::Landing, {12, 0, 0}, {}, 0, 0,
                                {.extension = .45, .footStagger = .30}};
    const auto parts = ski::scene::pose_jumper(model, snapshot, false);
    const auto back = parts[1].transform[3].x;
    const auto front = parts[9].transform[3].x;
    REQUIRE(std::abs(front - back - .30f) < 1e-5f);
    REQUIRE(std::abs((front + back) * .5f - snapshot.position.x) < 1e-5);
}

TEST_CASE("Forward flight posture brings head and hips closer to the skis", "[phys-06]") {
    using namespace ski::sim::physics;
    ski::render::SceneData scene;
    const auto model = ski::scene::add_jumper(scene);
    const auto rig = [&](double pitch) {
        return ski::scene::pose_jumper(model,
            JumpSnapshot{1, 0, JumpState::Flight, {}, {25, 0, 0}, pitch, 0, {.extension = 1}}, false);
    };
    const auto forward = rig(-1), upright = rig(1);
    REQUIRE(forward[0].transform == upright[0].transform);
    REQUIRE(forward[1].transform == upright[1].transform);
    REQUIRE(forward[4].transform[3].y < upright[4].transform[3].y - .4f);
    REQUIRE(forward[5].transform[3].y < upright[5].transform[3].y - .6f);
    REQUIRE(forward[5].transform[3].x > upright[5].transform[3].x + .6f);
}
