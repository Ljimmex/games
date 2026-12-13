#include "ski_scene/jumper.hpp"
#include "ski_sim/physics/ski_rig.hpp"
#include <glm/ext/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace ski::scene {
using V = glm::vec3;
using namespace sim::physics;

render::AthletePose pose_jumper(const JumperModel& rig,const JumpSnapshot& s,bool cue) {
    constexpr float half_pi=std::numbers::pi_v<float>*.5f;
    const V roll_axis{1,0,0}, pitch_axis{0,0,1};
    const SkiRig skis(s.pose);
    const float extension=float(s.pose.extension);
    const float flight=float(s.pose.flightBlend.angle);
    const auto root=glm::translate(glm::mat4(1),V(s.position)+V(0,float(s.pose.supportLift),0))
                  * glm::mat4(skis.axes);
    const float seated=s.state==JumpState::OnGate ? 1.f : s.state==JumpState::Inrun ?
        1.f-glm::smoothstep(0.f,.85f,float(s.position.x)-rig.gate_x) : 0.f;
    const float brace=float(s.pose.landingBlend);
    auto axis=[](float angle){return V(std::cos(angle),std::sin(angle),0);};
    const V ankle_center{0,float(ankle_height),0};
    V seat{};
    if(seated>0) {
        const V supported=rig.seat_top+V(0,rig.seated_hip_height,0);
        seat=V(glm::inverse(root)*glm::vec4(supported,1));
    }
    const LegRig legs(s.pose,skis,seat,seated);
    const V hip(legs.pelvis);
    const float torso=std::lerp(float(torso_angle(s.pose)),1.31f-float(s.pose.skiPitch),seated);
    render::AthletePose pose{};
    pose.takeoff_cue=cue;
    auto frame=[&](V origin,float angle){return glm::rotate(glm::translate(root,origin),angle,pitch_axis);};
    auto bind=[&](unsigned bone,const glm::mat4& m){pose.bones[bone]=m*rig.inverse_bind[bone];};
    bind(Pelvis,frame(hip,torso-half_pi));
    const auto neck=hip+.54f*axis(torso);
    const float gaze=std::lerp(.16f,torso*.40f-.28f,flight)+.5f*float(s.pose.neck.angle);
    const float head_pitch=std::lerp(std::clamp(gaze,-.42f,.35f),-float(s.pose.skiPitch)-.05f,seated);
    bind(Head,frame(neck,head_pitch));
    for(unsigned first : {LThigh,RThigh}) {
        const float side=first==LThigh?-1.f:1.f;
        const V binding(skis.binding(side));
        const auto& leg=legs.legs[ski_index(side)];
        const auto plane=glm::rotate(glm::mat4(1),float(leg.roll),roll_axis);
        const auto leg_frame=[&](V joint,float angle) {
            return glm::rotate(glm::translate(root,joint)*plane,angle-half_pi,pitch_axis);
        };
        bind(first,leg_frame(V(leg.socket),float(leg.thigh)));
        bind(first+1,leg_frame(V(leg.knee),float(leg.shin)));
        const auto foot=glm::translate(root,binding)*glm::mat4(skis.foot_axes(side));
        bind(first+2,glm::translate(foot,ankle_center));
        bind(first+3,glm::translate(foot,V(0,float(ski_pivot_height),0)));
        V shoulder=hip+.49f*axis(torso)+V(0,0,side*.195f);
        const float swing=std::lerp(-2.80f+extension*.28f,torso-3.14f,flight)+.4f*float(s.pose.arm.angle);
        const float tucked=std::lerp(std::clamp(swing,-3.18f,-2.20f),-1.34f-float(s.pose.skiPitch),seated);
        const float upper=std::lerp(tucked,-1.62f+.35f*float(s.pose.arm.angle),brace);
        const float bend=std::lerp(.70f-.60f*extension,.08f,flight);
        const float lower=upper+std::lerp(std::clamp(bend,.04f,.70f),.43f,seated);
        // Abduct both arms for balance. Use the same rotated upper arm to
        // place the elbow before undoing the exported A-pose rotation.
        const auto spread=glm::rotate(glm::mat4(1),-side*1.30f*brace,roll_axis);
        auto arm=[&](V joint,float angle) {
            return glm::rotate(frame(joint,angle+half_pi)*spread,side*std::atan2(.6f,.8f),roll_axis);
        };
        const V elbow=shoulder+glm::mat3(glm::rotate(glm::mat4(1),upper+half_pi,pitch_axis)*spread)*V(0,-.29f,0);
        bind(first+4,arm(shoulder,upper));
        bind(first+5,arm(elbow,lower));
    }
    return pose;
}
} // namespace ski::scene
