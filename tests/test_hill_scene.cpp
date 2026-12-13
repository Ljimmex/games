#include "ski_scene/hill_scene.hpp"
#include "ski_scene/jumper.hpp"
#include "ski_sim/physics/ski_rig.hpp"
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

TEST_CASE("Zakopane imports the v14 venue without a duplicate procedural terrace") {
    using namespace ski::sim::hill;
    const auto hill = load_hill(SKI_ZAKOPANE_HILL);
    const HillProfile profile(hill);
    const auto scene = ski::scene::build_hill_scene(hill, profile, 2027);
    const auto& mesh = scene.terrain;
    const auto sport = tessellate(profile);
    REQUIRE(hill.environment->winterScene.filename() == "zakopane-v14.glb");
    REQUIRE(mesh.vertices.size() > sport.vertices.size());
    for (auto section : {Surface::Inrun, Surface::Takeoff}) {
        const auto range = sport.surfaces[static_cast<std::size_t>(section)];
        for (auto i = range.first; i < range.first + range.count; ++i) {
            const auto& v = mesh.vertices[mesh.indices[i]];
            REQUIRE(v.position == sport.vertices[sport.indices[i]].position);
            REQUIRE(v.normal == sport.vertices[sport.indices[i]].normal);
            REQUIRE(v.packed_snow == 1.f);
        }
    }
    const auto seat = ski::scene::start_seat(profile, hill.start_gate()).contact();
    REQUIRE(std::abs(seat.y - profile.inrun().sample(seat.x).y) < 1.);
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
    REQUIRE(scene.instance_batches.size() == repeat.instance_batches.size());
    REQUIRE(scene.instance_batches.size() == other.instance_batches.size());
    REQUIRE(scene.instance_batches.size() > 1);
    for (std::size_t batch = 0; batch < scene.instance_batches.size(); ++batch) {
        REQUIRE(scene.instance_batches[batch].instances.size() > 1);
        REQUIRE(same_mesh(scene.instance_batches[batch].mesh, repeat.instance_batches[batch].mesh));
    }
    for (std::size_t i = 0; i < scene.markings.size(); ++i) {
        REQUIRE(same_mesh(scene.markings[i], repeat.markings[i]));
        REQUIRE(same_mesh(scene.markings[i], other.markings[i]));
    }
    for (std::size_t batch = 0; batch < scene.instance_batches.size(); ++batch) {
        const auto& instances = scene.instance_batches[batch].instances;
        for (std::size_t i = 0; i < instances.size(); ++i) {
            const auto& a = instances[i];
            const auto& b = repeat.instance_batches[batch].instances[i];
            const auto& c = other.instance_batches[batch].instances[i];
            REQUIRE(a.material == b.material);
            REQUIRE(a.transform == b.transform);
            REQUIRE_FALSE(a.transform == c.transform);
        }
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
    const auto initial_draws = ski::render::plan_instance_draws(scene);
    const auto one = instances.front();
    instances.assign(1, one);
    const auto one_draw = ski::render::plan_instance_draws(scene);
    const auto one_calls = ski::render::scene_draw_call_count(scene);
    instances.assign(1000, one);
    const auto thousand_draws = ski::render::plan_instance_draws(scene);
    REQUIRE(one_draw.size() == initial_draws.size());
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
    REQUIRE(known.markings.at(fall_index).vertices.size() > 4);
    for (const auto& vertex : known.markings.at(fall_index).vertices) {
        REQUIRE(std::abs(vertex.position.x - x) <= .096);
        REQUIRE(vertex.color == glm::vec3(.035f, .12f, .07f));
    }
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
    def.environment.reset();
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
        return pose_jumper(model,JumpSnapshot{1,0,JumpState::Flight,{},{25,0,0},pitch,0,
            {.extension=1,.bodyLean={.angle=pitch},.flightBlend={.angle=1}}},false);
    };
    const auto forward=pose(-1),upright=pose(1);
    REQUIRE(forward.bones[LSki]==upright.bones[LSki]);
    REQUIRE(forward.bones[LBoot]==upright.bones[LBoot]);
    REQUIRE(joint_position(model,forward,Pelvis).y<joint_position(model,upright,Pelvis).y-.4f);
    REQUIRE(joint_position(model,forward,Head).x>joint_position(model,upright,Head).x+.6f);
}

TEST_CASE("Boot and ski share a rigid binding through flight, telemark and falls", "[anim-03]") {
    const auto hill=ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL);
    for (bool prepare : {true,false}) {
        JumpSimulation sim(hill,{.gateNumber=14});
        ski::render::SceneData scene;
        const auto gate=std::ranges::find(hill.gates,14,&ski::sim::hill::Gate::number);
        const auto model=add_jumper(scene,SKI_JUMPER_MODEL,start_seat(sim.profile(),*gate),sim.snapshot());
        std::vector<size_t> vertices;
        for (size_t i=0;i<scene.skin.size();++i) {
            const auto bone=scene.skin[i].joints[0];
            if (bone==LSki || bone==RSki) vertices.push_back(i);
        }
        REQUIRE_FALSE(vertices.empty());
        double lowest=1.;
        for (int tick=1;tick<3400 && !sim.fall_settled() && sim.snapshot().state!=JumpState::Finished;++tick) {
            const auto lead=sim.estimated_time_to_lip();
            sim.advance_tick({.start=true,.telemark=prepare && tick>=1019,
                              .takeoff=lead && *lead<=ideal_lead_seconds,.reverseTelemark=true});
            const auto s=sim.interpolated(.5);
            const auto skin=pose_jumper(model,s,false);
            CAPTURE(tick,prepare);
            for (unsigned first : {LThigh,RThigh}) {
                const auto hip=joint_position(model,skin,first);
                const auto knee=joint_position(model,skin,first+1);
                const auto ankle=joint_position(model,skin,first+2);
                REQUIRE(std::abs(glm::length(hip-knee)-.45f)<.0001f);
                REQUIRE(std::abs(glm::length(knee-ankle)-.43f)<.0001f);
                // Equal skin transforms preserve every boot-to-binding offset in the asset.
                for (int col=0;col<4;++col)
                    REQUIRE(glm::length(skin.bones[first+2][col]-skin.bones[first+3][col])<.0001f);
            }
            if (tick%8 && s.state!=JumpState::Landing && s.state!=JumpState::Fall) continue;
            for (auto i : vertices) {
                const auto bone=scene.skin[i].joints[0];
                const auto point=skin.bones[bone]*glm::vec4(scene.athlete.vertices[i].position,1);
                if (point.x<0 || point.x>sim.profile().outrun().max_x()) continue;
                lowest=std::min(lowest,point.y-sim.profile().sample_height(point.x));
            }
        }
        REQUIRE(sim.landing_result());
        REQUIRE(sim.landing_result()->style==(prepare ? LandingStyle::Telemark : LandingStyle::Fall));
        REQUIRE(lowest>=-.0001);
        // The rectangular collision envelope includes the rounded tail and edges.
        REQUIRE(lowest<(prepare ? .001 : .010));
    }
}

TEST_CASE("Bracing opens both arms without separating the elbows", "[anim-06]") {
    JumperModel rig{};
    rig.inverse_bind.fill(glm::mat4(1));
    float width = 0.f;
    for (double blend : {0., .25, .50, .75, 1.}) {
        JumperPose pose{.extension=.35, .footStagger=.30, .landingBlend=blend};
        const auto skin=pose_jumper(rig,JumpSnapshot{0,0,JumpState::Flight,{},{},0,0,pose},false);
        for (auto arm : {LArm,RArm}) {
            const auto elbow=skin.bones[arm]*glm::vec4(0,-.8f*.29f,(arm==LArm ? -.6f : .6f)*.29f,1);
            REQUIRE(glm::length(elbow-skin.bones[arm+1][3])<1e-5f);
        }
        const float span=skin.bones[RForearm][3].z-skin.bones[LForearm][3].z;
        REQUIRE(span>width);
        width=span;
    }
    REQUIRE(width>.90f);
}

TEST_CASE("Foot constraints keep a full extension and extreme stagger reachable", "[anim-03]") {
    JumperModel rig{};
    rig.inverse_bind.fill(glm::mat4(1));
    for (double side : {-1.,1.}) {
        JumperPose pose{.extension=1.,.skiSpread=2.,.footStagger=side*2.,
                        .bodyLean={.angle=-1.},.flightBlend={.angle=1.}};
        pose.skis[0].yaw.angle=2.;
        pose.skis[1].yaw.angle=-2.;
        const auto skin=pose_jumper(rig,JumpSnapshot{0,0,JumpState::Flight,{},{},0,0,pose},false);
        REQUIRE(std::abs(skin.bones[RBoot][3].x-skin.bones[LBoot][3].x-side*max_stagger)<1e-5);
        REQUIRE(std::abs(skin.bones[RBoot][0].z-std::sin(max_ski_spread))<1e-5);
        const auto left_tail=skin.bones[LSki]*glm::vec4(-1.025f,0,.057f,1);
        const auto right_tail=skin.bones[RSki]*glm::vec4(-1.025f,0,-.057f,1);
        REQUIRE(right_tail.z-left_tail.z>=.01f);
        REQUIRE(std::abs(skin.bones[RThigh][3].z-skin.bones[LThigh][3].z-.28f)<1e-5f);
        for (unsigned first : {LThigh,RThigh}) {
            const auto knee=skin.bones[first]*glm::vec4(0,-.45f,0,1);
            const auto ankle=skin.bones[first+1]*glm::vec4(0,-.43f,0,1);
            REQUIRE(glm::length(knee-skin.bones[first+1][3])<1e-5f);
            REQUIRE(glm::length(ankle-skin.bones[first+2][3])<1e-5f);
        }
    }
}

TEST_CASE("Independent ski bones match collision frames and tilted ankles", "[anim-05]") {
    JumperModel rig{};
    rig.inverse_bind.fill(glm::mat4(1));
    JumperPose pose{.extension=1., .skiPitch=-.3, .bank=.24, .footStagger=.3, .flightBlend={.angle=1.}};
    pose.skis[0]={{-.20},{.40},{-.22}};
    pose.skis[1]={{.15},{-.12},{.21}};
    const SkiRig skis(pose);
    const auto skin=pose_jumper(rig,JumpSnapshot{0,0,JumpState::Flight,{},{},0,0,pose},false);
    for (double side : ski_sides) {
        const auto first=side<0 ? LThigh : RThigh;
        const auto& ski=skin.bones[first+3];
        const auto& boot=skin.bones[first+2];
        const auto ankle=skin.bones[first+1]*glm::vec4(0,-.43f,0,1);
        REQUIRE(glm::length(ankle-boot[3])<1e-5f);
        REQUIRE(glm::length(boot[3]-ski*glm::vec4(0,.09f,0,1))<1e-5f);
        for (double station : ski_stations) {
            const auto running=glm::vec3(ski*glm::vec4(float(station),-float(ski_pivot_height),0,1));
            REQUIRE(glm::length(running-glm::vec3(skis.offset(side,station)))<1e-5f);
        }
    }
}

