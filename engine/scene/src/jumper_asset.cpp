#include "ski_scene/jumper.hpp"
#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/glm_element_traits.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace ski::scene {
namespace {
template<class T>
std::vector<T> read(const fastgltf::Asset& asset, std::size_t index) {
    const auto& accessor = asset.accessors.at(index);
    if (accessor.type != fastgltf::ElementTraits<T>::type)
        throw std::runtime_error("Unexpected athlete accessor shape");
    std::vector<T> data(accessor.count);
    fastgltf::copyFromAccessor<T>(asset,accessor,data.data());
    return data;
}

void load_skin(const std::filesystem::path& path, JumperModel& model, render::SceneData& scene) {
    using namespace fastgltf;
    Parser parser;
    auto buffer=GltfDataBuffer::FromPath(path);
    if (buffer.error()!=Error::None) throw std::runtime_error("Cannot open athlete asset: "+path.string());
    auto parsed=parser.loadGltf(buffer.get(),path.parent_path(),Options::LoadExternalBuffers);
    if (parsed.error()!=Error::None || validate(parsed.get())!=Error::None)
        throw std::runtime_error("Invalid athlete glTF: "+path.string());
    const auto& asset=parsed.get();
    const auto& skin=asset.skins.at(0);
    constexpr std::array<std::string_view,BoneCount> names{"Pelvis","Head","LeftThigh","LeftShin","LeftBoot",
        "LeftSki","LeftArm","LeftForearm","RightThigh","RightShin","RightBoot","RightSki","RightArm","RightForearm"};
    if(skin.joints.size()!=BoneCount || !skin.inverseBindMatrices)
        throw std::runtime_error("Incompatible athlete rig");
    const auto binds=read<glm::mat4>(asset,*skin.inverseBindMatrices);
    std::array<unsigned,BoneCount> remap{};
    std::array<bool,BoneCount> found{};
    for (unsigned i=0;i<BoneCount;++i) {
        const auto& name=asset.nodes.at(skin.joints[i]).name;
        auto it=std::find(names.begin(),names.end(),name);
        if(it==names.end() || found[it-names.begin()]) throw std::runtime_error("Unexpected athlete joint: "+name);
        remap[i]=static_cast<unsigned>(it-names.begin());
        found[remap[i]]=true;
        model.inverse_bind[remap[i]]=binds.at(i);
    }
    const auto& primitive=asset.meshes.at(0).primitives.at(0);
    auto attribute=[&](const char* name) {
        auto it=primitive.findAttribute(name);
        if(it==primitive.attributes.end()) throw std::runtime_error(std::string("Missing athlete attribute ")+name);
        return it->accessorIndex;
    };
    auto pos=read<glm::vec3>(asset,attribute("POSITION"));
    auto normal=read<glm::vec3>(asset,attribute("NORMAL"));
    auto color=read<glm::vec3>(asset,attribute("COLOR_0"));
    auto joint=read<glm::u16vec4>(asset,attribute("JOINTS_0"));
    auto weights=read<glm::vec4>(asset,attribute("WEIGHTS_0"));
    if (!primitive.indicesAccessor || primitive.type!=PrimitiveType::Triangles)
        throw std::runtime_error("Athlete must use indexed triangles");
    auto& mesh=scene.athlete;
    mesh.indices=read<std::uint32_t>(asset,*primitive.indicesAccessor);
    mesh.vertices.reserve(pos.size());
    scene.skin.reserve(pos.size());
    for(size_t i=0;i<pos.size();++i) {
        mesh.vertices.push_back({pos[i],normal.at(i),{},color.at(i)});
        render::SkinInfluence influence{};
        influence.weights=weights.at(i);
        for(unsigned j=0;j<4;++j)
            influence.joints[j]=static_cast<uint16_t>(remap.at(joint.at(i)[j]));
        scene.skin.push_back(influence);
    }
}
}

// Fit the dressed athlete, including the back of the thighs, to the actual seat.
// This one-time fit also handles gates at the clamped upper end of a profile.
JumperModel add_jumper(render::SceneData& scene,const std::filesystem::path& asset,
                       const StartSeat& seat,const sim::physics::JumpSnapshot& gate) {
    JumperModel model{};
    model.seat_top=seat.contact();
    model.gate_x=float(gate.position.x);
    load_skin(asset,model,scene);
    for (int pass=0;pass<6;++pass) {
        const auto pose=pose_jumper(model,gate,false);
        float lowest=std::numeric_limits<float>::max();
        for(size_t i=0;i<scene.skin.size();++i) {
            const auto& v=scene.athlete.vertices[i];
            if (v.position.y<.76f || v.position.y>1.10f || std::abs(v.position.z)>.24f) continue;
            const auto& skin=scene.skin[i];
            glm::vec4 p{};
            for(int j=0;j<4;++j)
                p+=skin.weights[j]*(pose.bones[skin.joints[j]]*glm::vec4(v.position,1));
            if(std::abs(p.x-model.seat_top.x)<.085f) lowest=std::min(lowest,p.y);
        }
        if (lowest==std::numeric_limits<float>::max()) throw std::runtime_error("Seat outside athlete rig");
        const float gap=lowest-model.seat_top.y;
        if(std::abs(gap)<.001f) break;
        model.seated_hip_height-=gap;
    }
    scene.athlete_pose=pose_jumper(model,gate,false);
    return model;
}
} // namespace ski::scene
