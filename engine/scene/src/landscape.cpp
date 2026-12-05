#include "landscape.hpp"
#include "mesh_builders.hpp"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>
#include <glm/ext/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <memory>
#include <random>

namespace ski::scene {
namespace {
using namespace detail;

// Compact grid near the track, coarser rings out to the edge of the DEM.
std::vector<float> stations() {
    std::vector<float> positive{0};
    for (float r = 0; r < 2304;) {
        const float spacing = r < 240 ? 4.f : (r < 640 ? 12.f : 32.f);
        r = std::min(r + spacing,2304.f);
        positive.push_back(r);
    }
    std::vector<float> all;
    for (auto i=positive.rbegin(); i!=positive.rend()-1; ++i) all.push_back(-*i);
    all.insert(all.end(),positive.begin(),positive.end());
    return all;
}

class Heightfield {
    int width{}, height{};
    std::unique_ptr<stbi_us,decltype(&stbi_image_free)> image{nullptr,stbi_image_free};
public:
    explicit Heightfield(const std::filesystem::path& path) {
        int channels{};
        const auto filename = path.string();
        if (!stbi_is_16_bit(filename.c_str()))
            throw std::runtime_error("Expected a 16-bit terrain heightmap: "+filename);
        image.reset(stbi_load_16(filename.c_str(), &width,&height,&channels,1));
        if (!image || width<2 || height<2) throw std::runtime_error("Invalid DEM: "+filename);
    }
    float sample(float x,float z) const {
        float col=std::clamp(z/16.f+(width-1)*.5f,0.f,float(width-1));
        float row=std::clamp(x/16.f+(height-1)*.5f,0.f,float(height-1));
        int a=std::min(int(col),width-2), b=std::min(int(row),height-2);
        auto at=[&](int i,int j){return float(image.get()[j*width+i]);};
        return std::lerp(std::lerp(at(a,b),at(a+1,b),col-a),
                         std::lerp(at(a,b+1),at(a+1,b+1),col-a),row-b);
    }
};
}

sim::hill::MeshData make_spruce(bool distant) {
    MeshData mesh;
    for (int i=0; i<6; ++i) {
        const float a=i*1.04719755f, b=(i+1)*1.04719755f;
        const V axisA{std::cos(a),0,std::sin(a)}, axisB{std::cos(b),0,std::sin(b)};
        const V crown{0,.74f,0}, tip{0,1.005f,0};
        face(mesh,axisB*.016f,axisA*.016f,crown+axisA*.007f,crown+axisB*.007f,V(.105,.075,.05));
        tri(mesh,crown+axisB*.007f,crown+axisA*.007f,tip,V(.035,.075,.052));
    }
    std::mt19937 rng(1061);
    auto unit=[&]{return float(rng()>>8)/16777216.f;};
    const int tiers=distant ? 6 : 12;
    for (int k=0;k<tiers;++k) {
        float s=(k+.2f)/tiers;
        float y=.17f+.82f*s;
        int limbs=distant ? 5 : 10;
        for (int b=0;b<limbs;++b) {
            float angle=6.283185f*(b+.73f*k+.35f*unit())/limbs;
            V outward{std::cos(angle),0,std::sin(angle)}, across{-outward.z,0,outward.x};
            float r=(.15f+.065f*unit())*std::pow(1.f-s,.76f);
            V root{0,y+.060f*(1.f-s),0}, end=outward*r+V(0,y-.115f*(1-s),0);
            V mid=glm::mix(root,end,.49f)+V(0,.012f,0);
            auto ink=glm::mix(V(.015,.048,.036),V(.09,.17,.13),unit());
            for(int side : {-1,1}) {
                V skirt=mid+outward*(.10f*r)+across*(r*.52f*side)-V(0,.065f*(1-s),0);
                // Snow rests on the ridge; the hanging needle tips show through.
                V frost=glm::mix(ink,V(.51,.57,.56),.10f+.28f*unit());
                const auto first=mesh.vertices.size();
                if (side>0) {
                    tri(mesh,root,skirt,mid,ink);
                    tri(mesh,mid,skirt,end,ink);
                } else {
                    tri(mesh,root,mid,skirt,ink);
                    tri(mesh,mid,end,skirt,ink);
                }
                for(auto i=first;i<mesh.vertices.size();++i)
                    if(mesh.vertices[i].position==mid || mesh.vertices[i].position==root)
                        mesh.vertices[i].color=frost;
            }
        }
    }
    return mesh;
}

double inrun_ground_height(const sim::hill::ProfilePoint& station, double lip_ground) {
    const double uphill = std::clamp(-station.x / 32., 0., 1.);
    return station.y + std::lerp(lip_ground, -1.15, uphill * uphill * (3. - 2. * uphill));
}

void add_landscape(render::SceneData& scene,const sim::hill::HillProfile& p,
                   const std::filesystem::path& file,std::uint32_t seed,bool gate_terrace) {
    Heightfield dem(file);
    const float datum=dem.sample(0,0);
    const auto& in=p.inrun();
    const float bottom=float(p.outrun().max_x());
    const float base=float(p.landing().knots().front().y)-1.f;
    auto elevation=[&](float x,float z) {
        double station=std::clamp(double(x),in.min_x(),p.outrun().max_x());
        const auto sample=station<0 ? in.sample(station) : ground(p,station).sample(station);
        float y=station<0 ? std::lerp(base,float(sample.y),.4f)-.36f : float(sample.y)-.45f;
        if (gate_terrace && station<0) {
            const float crossfall = std::clamp((-z-5.f)*.19f,0.f,6.f);
            y = float(inrun_ground_height(sample, p.landing().knots().front().y - .45)) +
                crossfall * std::clamp(float(-station)/25.f,0.f,1.f);
        }
        float edge=station<0 ? 11.f : float(sample.width)*.5f+14.f;
        float margin=static_cast<float>(std::hypot(double(x)-station,double(std::max(0.f,std::abs(z)-edge))));
        float t=std::clamp(margin/72.f,0.f,1.f);
        return std::lerp(y,dem.sample(x,z)-datum-4.f,t*t*(3-2*t));
    };
    auto& mesh=scene.terrain;
    const auto coords=stations();
    auto first=static_cast<uint32_t>(mesh.vertices.size());
    const auto n=static_cast<uint32_t>(coords.size());
    for (unsigned i=0;i<n;++i) {
        float x=coords[i];
        for (unsigned j=0;j<n;++j) {
            float z=coords[j], y=elevation(x,z);
            V normal=glm::normalize(V(elevation(x-1,z)-elevation(x+1,z),2.f,
                                      elevation(x,z-1)-elevation(x,z+1)));
            float grain=.5f+.5f*std::sin(.014f*x+.025f*z+std::sin(.033f*x));
            V color=glm::mix(V(.49,.57,.60),V(.75,.80,.80),grain);
            color=glm::mix(V(.22,.24,.23),color,std::clamp((normal.y-.45f)*2.8f,0.f,1.f));
            mesh.vertices.push_back({{x,y,z},normal,{x,z},color});
            if(i+1<n && j+1<n) {
                unsigned v=first+i*n+j;
                mesh.indices.insert(mesh.indices.end(),{v,v+1,v+n,v+n,v+1,v+n+1});
            }
        }
    }
    std::mt19937 rng(seed);
    auto unit=[&]{return float(rng()>>8)/16777216.f;};
    render::InstanceBatch near, far;
    near.mesh=make_spruce(false);
    far.mesh=make_spruce(true);
    for (int i=0;i<4700;++i) {
        float radius=i<1350 ? 235.f : 1080.f;
        float x=(unit()*2-1)*radius, z=(unit()*2-1)*radius;
        if (x>=in.min_x()-8 && x<=bottom+35 && std::abs(z)<42) continue;
        if (x>bottom+25 && std::abs(z)<150) continue; // open stadium and valley
        float glade=std::sin(x*.037f)+std::sin(z*.062f)+std::sin(.021f*(x+z));
        if (glade>1.45f) continue;
        float height=7.f+10.f*unit();
        auto transform=glm::translate(glm::mat4(1),V(x,elevation(x,z)-.35f,z));
        transform=glm::rotate(transform,unit()*6.283185f,V(0,1,0));
        auto& batch=std::abs(z)<85 && x>-140 && x<bottom+20 ? near : far;
        batch.instances.push_back({glm::scale(transform,V(height)),0});
    }
    if (gate_terrace) {
        // A belt on the hillside behind the gates. The near side stays open for cameras.
        for (int row=0; row<3; ++row) {
            for (float x=float(in.min_x())-14.f; x<-8.f; x+=5.f+3.f*unit()) {
                float z=-21.f-row*8.f-5.f*unit();
                float height=6.f+4.f*unit();
                auto trunk=glm::translate(glm::mat4(1),V(x,elevation(x,z)-.30f,z));
                trunk=glm::rotate(trunk,6.283185f*unit(),V(0,1,0));
                near.instances.push_back({glm::scale(trunk,V(height)),0});
            }
        }
    }
    scene.instance_batches.push_back(std::move(near));
    scene.instance_batches.push_back(std::move(far));
}
} // namespace ski::scene
