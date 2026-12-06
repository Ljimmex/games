#include "ski_scene/jumper.hpp"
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
    const bool flying=s.state==JumpState::Takeoff || s.state==JumpState::Flight;
    const float extension=s.state==JumpState::Fall ?
        std::lerp(float(s.pose.extension),.12f,float(s.pose.fallProgress)) : float(s.pose.extension);
    auto root=glm::translate(glm::mat4(1),V(s.position));
    if(flying) root=glm::rotate(root,float(std::atan2(-s.velocity.z,std::max(1.,s.velocity.x))),V(0,1,0));
    root=glm::rotate(root,float(s.pose.skiPitch),pitch_axis);
    root=glm::rotate(root,float(s.pose.bank),roll_axis);
    const float seated=s.state==JumpState::OnGate ? 1.f : s.state==JumpState::Inrun ?
        1.f-glm::smoothstep(0.f,.85f,float(s.position.x)-rig.gate_x) : 0.f;
    float upright=.5f*(1.f+float(s.pose.bodyLean.angle));
    float shin=std::lerp(.72f,flying?std::lerp(.40f,1.40f,upright):1.40f,extension)+.22f*float(s.pose.knee.angle);
    float thigh=std::lerp(2.92f,flying?std::lerp(.35f,1.89f,upright):1.89f,extension)-.30f*float(s.pose.knee.angle);
    auto axis=[](float angle){return V(std::cos(angle),std::sin(angle),0);};
    V hip=V(0,.13f,0)+.43f*axis(shin)+.45f*axis(thigh);
    if(seated>0) {
        V supported=rig.seat_top+V(0,rig.seated_hip_height,0);
        hip=glm::mix(hip,V(glm::inverse(root)*glm::vec4(supported,1)),seated);
    }
    float torso=s.state==JumpState::Fall ? std::lerp(.35f,-.85f,float(s.pose.fallProgress)) :
        std::lerp(.40f,flying?std::lerp(.08f,1.20f,upright):.94f,extension);
    torso+=.12f*float(s.pose.hip.angle);
    torso=std::lerp(torso,1.31f-float(s.pose.skiPitch),seated);
    render::AthletePose pose{};
    pose.takeoff_cue=cue;
    auto frame=[&](V origin,float angle){return glm::rotate(glm::translate(root,origin),angle,pitch_axis);};
    auto bind=[&](unsigned bone,const glm::mat4& m){pose.bones[bone]=m*rig.inverse_bind[bone];};
    bind(Pelvis,frame(hip,torso-half_pi));
    const auto neck=hip+.54f*axis(torso);
    const float head_pitch=std::lerp(flying?torso*.40f-.28f:.16f,-float(s.pose.skiPitch)-.05f,seated)
                          +.5f*float(s.pose.neck.angle);
    bind(Head,frame(neck,head_pitch));
    for(unsigned first : {LThigh,RThigh}) {
        const float side=first==LThigh?-1.f:1.f;
        const V ankle{side*.5f*float(s.pose.footStagger),.13f,side*.14f};
        const V thigh_joint=hip+V(0,0,ankle.z);
        const auto delta=thigh_joint-ankle;
        float shin_angle=shin, thigh_angle=thigh;
        if(seated>0 || s.pose.footStagger!=0) {
            // Two-link IK, positive forward knee. Feet remain in the tracks as the pelvis leaves the seat.
            const float length=std::clamp(std::hypot(delta.x,delta.y),.021f,.87999f);
            float cosine=(length*length+.43f*.43f-.45f*.45f)/(.86f*length);
            shin_angle=std::atan2(delta.y,delta.x)-std::acos(std::clamp(cosine,-1.f,1.f));
            const V upper=delta-.43f*axis(shin_angle);
            thigh_angle=std::atan2(upper.y,upper.x);
        }
        V knee=ankle+.43f*axis(shin_angle);
        bind(first,frame(thigh_joint,thigh_angle-half_pi));
        bind(first+1,frame(knee,shin_angle-half_pi));
        bind(first+2,glm::translate(root,ankle));
        auto ski=glm::translate(root,V(ankle.x,.036f,ankle.z));
        bind(first+3,glm::rotate(ski,-side*float(s.pose.skiSpread),V(0,1,0)));
        V shoulder=hip+.49f*axis(torso)+V(0,0,side*.195f);
        float upper=std::lerp(-2.80f+extension*.28f,-1.34f-float(s.pose.skiPitch),seated)
                   +.4f*float(s.pose.arm.angle);
        float lower=std::lerp(-2.10f-extension*.55f,-.91f-float(s.pose.skiPitch),seated);
        // Undo the exported A-pose abduction before orienting the arm in the ski frame.
        auto arm=[&](V joint,float angle) {
            return glm::rotate(frame(joint,angle+half_pi),side*std::atan2(.6f,.8f),roll_axis);
        };
        bind(first+4,arm(shoulder,upper));
        bind(first+5,arm(shoulder+.29f*axis(upper),lower));
    }
    return pose;
}
} // namespace ski::scene
