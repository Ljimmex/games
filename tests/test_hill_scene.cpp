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

TEST_CASE("Zakopane gate terrace follows the sports surface and seats the athlete at the selected gate") {
    using namespace ski::sim::hill;
    const auto hill = load_hill(SKI_ZAKOPANE_HILL);
    const HillProfile profile(hill);
    const auto scene = ski::scene::build_hill_scene(hill, profile, 2027);
    const auto& mesh = scene.terrain;
    const auto sport = tessellate(profile);
    for (auto section : {Surface::Inrun, Surface::Takeoff}) {
        const auto range = sport.surfaces[static_cast<std::size_t>(section)];
        for (auto i = range.first; i < range.first + range.count; ++i) {
            const auto& v = mesh.vertices[mesh.indices[i]];
            REQUIRE(v.position == sport.vertices[sport.indices[i]].position);
            REQUIRE(v.normal == sport.vertices[sport.indices[i]].normal);
            REQUIRE(v.packed_snow == 0.f);
        }
    }
    const auto beam = ski::scene::start_seat(profile,hill.start_gate());
    const auto seat = beam.contact();
    REQUIRE(std::ranges::any_of(mesh.vertices, [&](const auto& v) {
        return std::abs(v.position.x - (seat.x + .085)) < .001 &&
               std::abs(v.position.y - seat.y) < .001 &&
               std::abs(v.position.z - .26) < .001;
    }));
    // One white rectangle per station, on the downhill vertical riser (+X).
    std::vector<float> plates;
    for (size_t i=0;i+3<mesh.vertices.size();++i) {
        const auto& v=mesh.vertices[i];
        if (v.position.x>=0 || v.position.z<0 || v.normal.x<.999f || v.color!=glm::vec3(.84f,.85f,.81f)) continue;
        REQUIRE(v.position.z>profile.inrun().sample(std::clamp(double(v.position.x),profile.inrun().min_x(),0.)).width*.5);
        plates.push_back(v.position.x);
        i+=3;
    }
    std::sort(plates.begin(),plates.end());
    REQUIRE(plates.size()==hill.gates.size());
    std::vector<double> stations;
    for(const auto& g:hill.gates) stations.push_back(profile.inrun_x_at_s(g.sInrunMeters));
    std::sort(stations.begin(),stations.end());
    for(size_t i=0;i<plates.size();++i) {
        const double edge=i+1<plates.size() ? (stations[i]+stations[i+1])*.5 : stations[i]+.26;
        REQUIRE(std::abs(plates[i]-edge-.003)<.001);
    }
}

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

namespace {
using namespace ski::scene;
using namespace ski::sim::physics;

glm::vec3 joint_position(const JumperModel& rig, const ski::render::AthletePose& pose, unsigned bone) {
    return glm::vec3((pose.bones[bone]*glm::inverse(rig.inverse_bind[bone]))[3]);
}
float seat_gap(const ski::render::SceneData& scene,const JumperModel& rig,const ski::render::AthletePose& pose) {
    float gap=100.f;
    for(size_t i=0;i<scene.skin.size();++i) {
        const auto v=scene.athlete.vertices[i].position;
        if(v.y<.76f || v.y>1.10f || std::abs(v.z)>.24f) continue;
        glm::vec4 p{};
        for(unsigned j=0;j<4;++j)
            p+=scene.skin[i].weights[j]*(pose.bones[scene.skin[i].joints[j]]*glm::vec4(v,1));
        if(std::abs(p.x-rig.seat_top.x)<.085f) gap=std::min(gap,p.y-rig.seat_top.y);
    }
    return gap;
}
}

TEST_CASE("Dressed jumper rests on the selected seat with skis in the grooves", "[jumper]") {
    for(auto file : {SKI_TEST_HILL,SKI_ZAKOPANE_HILL}) {
        const auto hill=ski::sim::hill::load_hill(file);
        for(const auto gate : {hill.gates.front(),hill.start_gate(),hill.gates.back()}) {
            JumpSimulation sim(hill,{.gateNumber=gate.number});
            ski::render::SceneData scene;
            const auto rig=add_jumper(scene,SKI_JUMPER_MODEL,start_seat(sim.profile(),gate),sim.snapshot());
            const auto pose=scene.athlete_pose;
            REQUIRE(std::abs(seat_gap(scene,rig,pose))<.003f);
            REQUIRE(joint_position(rig,pose,Head).y > rig.seat_top.y+.48f);
            REQUIRE(std::abs(joint_position(rig,pose,LSki).z+.14f)<.001f);
            REQUIRE(std::abs(joint_position(rig,pose,RSki).z-.14f)<.001f);
            sim.advance_tick({.start=true});
            auto next=pose_jumper(rig,sim.snapshot(),false);
            REQUIRE(glm::length(joint_position(rig,next,Pelvis)-joint_position(rig,pose,Pelvis))<.025f);
        }
    }
}

TEST_CASE("Athlete skin, fixed ski length, takeoff cue and V style", "[phys-03]") {
    const auto hill=ski::sim::hill::load_hill(SKI_TEST_HILL);
    JumpSimulation sim(hill);
    ski::render::SceneData scene;
    const auto model=add_jumper(scene,SKI_JUMPER_MODEL,start_seat(sim.profile(),hill.start_gate()),sim.snapshot());
    const auto& mesh=scene.athlete;
    REQUIRE(scene.skin.size()==mesh.vertices.size());
    size_t blended=0;
    float tail=10, tip=-10;
    for(size_t i=0;i<scene.skin.size();++i) {
        const auto& s=scene.skin[i];
        REQUIRE(std::abs(glm::dot(s.weights,glm::vec4(1))-1.f)<1e-5f);
        REQUIRE(std::abs(glm::length(mesh.vertices[i].normal)-1.f)<1e-4f);
        if(s.weights[1]>.05f) ++blended;
        if(s.joints[0]==LSki) {
            tip=std::max(tip,mesh.vertices[i].position.x);
            tail=std::min(tail,mesh.vertices[i].position.x);
        }
    }
    REQUIRE(blended>0);
    REQUIRE(std::abs(tip-tail-2.45f)<.001f);
    for(size_t i=0;i<mesh.indices.size();i+=3) {
        auto a=mesh.vertices.at(mesh.indices[i]).position, b=mesh.vertices.at(mesh.indices[i+1]).position,
             c=mesh.vertices.at(mesh.indices[i+2]).position;
        REQUIRE(glm::length(glm::cross(b-a,c-a))>0);
    }
    const auto cue=pose_jumper(model,sim.snapshot(),true);
    REQUIRE(cue.takeoff_cue);
    REQUIRE(cue.bones==scene.athlete_pose.bones);
    for(int i=0;i<2000 && !sim.lip_speed_kmh();++i) {
        const auto lead=sim.estimated_time_to_lip();
        sim.advance_tick({.start=true,.takeoff=lead && *lead<=ideal_lead_seconds});
    }
    for(int i=0;i<20;++i) sim.advance_tick({});
    const auto air=pose_jumper(model,sim.interpolated(.5),false);
    REQUIRE(air.bones[LSki][0].z<0);
    REQUIRE(air.bones[RSki][0].z>0);
    REQUIRE(std::abs(glm::length(glm::vec3(air.bones[LSki][0]))-1.f)<.001f);
}

TEST_CASE("Skin follows telemark and flight pitch", "[phys-05][phys-06]") {
    const auto hill=ski::sim::hill::load_hill(SKI_TEST_HILL);
    JumpSimulation sim(hill);
    ski::render::SceneData scene;
    const auto model=add_jumper(scene,SKI_JUMPER_MODEL,start_seat(sim.profile(),hill.start_gate()),sim.snapshot());
    const JumpSnapshot landing{0,0,JumpState::Landing,{12,0,0},{},0,0,{.extension=.45,.footStagger=.30}};
    auto land=pose_jumper(model,landing,false);
    float back=joint_position(model,land,LBoot).x,front=joint_position(model,land,RBoot).x;
    REQUIRE(std::abs(front-back-.30f)<1e-5f);
    REQUIRE(std::abs((front+back)*.5f-12.f)<1e-5f);
    auto pose=[&](double pitch){
        return pose_jumper(model,JumpSnapshot{1,0,JumpState::Flight,{},{25,0,0},pitch,0,{.extension=1}},false);
    };
    const auto forward=pose(-1),upright=pose(1);
    REQUIRE(forward.bones[LSki]==upright.bones[LSki]);
    REQUIRE(forward.bones[LBoot]==upright.bones[LBoot]);
    REQUIRE(joint_position(model,forward,Pelvis).y<joint_position(model,upright,Pelvis).y-.4f);
    REQUIRE(joint_position(model,forward,Head).x>joint_position(model,upright,Head).x+.6f);
}

