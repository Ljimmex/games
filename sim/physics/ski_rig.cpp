#include "ski_sim/physics/ski_rig.hpp"

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>

namespace ski::sim::physics {
namespace {
constexpr glm::dvec3 up{0, 1, 0};
constexpr double half_width = .057;

// Uncalibrated game parameters in kg m², N m/rad, N m s/rad and rad/s.
struct Drive {
    double inertia, stiffness, damping, maxRate;

    void advance(JointState& state, double target, double torque, double lo, double hi, double dt) const {
        // I * acceleration = K * (target - angle) - D * rate + external torque.
        update_joint(state, target + torque / stiffness,
                     {stiffness / inertia, damping / inertia, lo, hi, maxRate}, dt);
    }
};
constexpr Drive pitch_drive{1.05, 230., 19., 2.4};
constexpr Drive yaw_drive{1.10, 400., 31., 2.8};
constexpr Drive roll_drive{.07, 45., 2.4, 3.5};
}

SkiRig::SkiRig(const JumperPose& pose)
    : stagger(std::clamp(pose.footStagger, -max_stagger, max_stagger)) {
    auto frame = glm::rotate(glm::dmat4(1), pose.skiYaw, up);
    frame = glm::rotate(frame, pose.skiPitch, glm::dvec3(0, 0, 1));
    axes = glm::dmat3(glm::rotate(frame, pose.bank, glm::dvec3(1, 0, 0)));
    for (double side : ski_sides) {
        const auto& ski = pose.skis[ski_index(side)];
        const double opening = std::clamp(-side * ski.yaw.angle, 0., max_ski_spread);
        spread = std::max(spread, opening); // allow room for the wider ski
        auto foot = glm::rotate(glm::dmat4(1), -side * opening, up);
        const double pitch = std::clamp(ski.pitch.angle, -max_ski_pitch, max_ski_pitch);
        const double roll = std::clamp(ski.roll.angle, -max_ski_roll, max_ski_roll);
        foot = glm::rotate(foot, pitch, glm::dvec3(0, 0, 1));
        feet[ski_index(side)] = glm::dmat3(glm::rotate(foot, roll, glm::dvec3(1, 0, 0)));
    }
}

LegRig::LegRig(const JumperPose& pose, const SkiRig& skis, glm::dvec3 seat, double seated) {
    constexpr double shin_length = .43, thigh_length = .45;
    constexpr double reach = shin_length + thigh_length - .00001;
    constexpr glm::dvec3 center{0, ankle_height, 0};
    const auto axis = [](double a) { return glm::dvec3(std::cos(a), std::sin(a), 0); };
    const double lean = pose.bodyLean.angle;
    const double shin = std::lerp(std::lerp(.72, 1.40, pose.extension), .61 + .33 * lean,
                                  pose.flightBlend.angle) + .22 * pose.knee.angle;
    const double thigh = std::lerp(std::lerp(2.92, 1.89, pose.extension), .91 + .54 * lean,
                                   pose.flightBlend.angle) - .30 * pose.knee.angle;
    auto direction = shin_length * axis(shin) + thigh_length * axis(thigh);
    // Move the pelvis toward the forward boot. The trailing leg has to
    // reach farther, while the leading knee has room to flex under load.
    const double step = std::abs(skis.stagger) / max_stagger;
    const glm::dvec3 brace{.025 + .095 * step, .65 - .04 * step + pose.legReserve, 0};
    direction = glm::mix(direction, brace, pose.landingBlend);
    direction.y -= max_compression * pose.impactCompression;
    direction = glm::mix(direction, seat - center, seated);
    direction.y = std::max(.08, direction.y);
    direction.z = 0.;

    // Intersect the intended displacement with BOTH reach spheres first.
    const double a = glm::dot(direction, direction);
    double scale = 1.;
    for (double side : ski_sides) {
        auto& leg = legs[ski_index(side)];
        leg.ankle = skis.binding(side) + skis.foot_axes(side) * center;
        const auto origin = center + glm::dvec3(0, 0, side * track_half_width) - leg.ankle;
        const double b = glm::dot(direction, origin);
        const double c = glm::dot(origin, origin) - reach * reach;
        scale = std::min(scale, (std::sqrt(b*b - a*c) - b) / a);
    }
    pelvis = center + scale * direction;
    for (double side : ski_sides) {
        auto& leg = legs[ski_index(side)];
        leg.socket = pelvis + glm::dvec3(0, 0, side * track_half_width);
        const auto d = leg.socket - leg.ankle;
        const double rise = std::hypot(d.y, d.z);
        const double length = std::hypot(d.x, rise);
        const double cosine = (length*length + shin_length*shin_length - thigh_length*thigh_length)
                            / (2. * shin_length * length);
        leg.roll = std::atan2(d.z, d.y);
        leg.shin = std::atan2(rise, d.x) - std::acos(std::clamp(cosine, -1., 1.));
        const auto lower = shin_length * axis(leg.shin);
        leg.knee = leg.ankle + glm::dvec3(lower.x, lower.y * d.y / rise, lower.y * d.z / rise);
        leg.thigh = std::atan2(rise - lower.y, d.x - lower.x);
        // Stop at the first knee's flexion limit (minimum hip-to-ankle length).
        constexpr double folded = .36;
        const double min_rise = std::sqrt(std::max(0., folded*folded - d.x*d.x - d.z*d.z));
        travel = std::min(travel, std::max(0., d.y - std::max(.08, min_rise)));
    }
}

SkiAxes::SkiAxes(const SkiRig& rig, double side) {
    yaw = rig.axes[1];
    roll = rig.axes * rig.foot_axes(side)[0];
    pitch = glm::normalize(glm::cross(roll, yaw));
}

void advance_skis(JumperPose& pose, const FlightLoads& loads, double balance, double dt) {
    if (dt == 0.) return;
    const SkiRig rig(pose);
    const double steering = balance * pose.flightBlend.angle;
    for (double side : ski_sides) {
        const auto index = ski_index(side);
        auto& ski = pose.skis[index];
        const auto& moment = loads.skis[index].moment;
        const SkiAxes axes(rig, side);
        const double opening = std::clamp(pose.skiSpread * (1. + side * .20 * steering), 0., max_ski_spread);
        pitch_drive.advance(ski.pitch, side * .045 * steering, glm::dot(moment, axes.pitch),
                            -max_ski_pitch, max_ski_pitch, dt);
        yaw_drive.advance(ski.yaw, -side * opening, glm::dot(moment, axes.yaw),
                          side < 0 ? 0. : -max_ski_spread, side < 0 ? max_ski_spread : 0., dt);
        roll_drive.advance(ski.roll, .06 * steering - side * .14 * opening, glm::dot(moment, axes.roll),
                           -max_ski_roll, max_ski_roll, dt);
    }
}

glm::dvec3 SkiRig::binding(double side) const {
    // Let the tails converge as the feet move apart. Reserve the full
    // running width even at maximum V, where the tails are closest.
    const double tail_clearance = track_half_width - half_width - .005;
    const double opening = std::sin(spread);
    const double separation = track_half_width +
        (-ski_stations.front() - tail_clearance / std::sin(max_ski_spread)) * opening;
    return {side * .5 * stagger, 0, side * separation};
}

glm::dvec3 SkiRig::offset(double side, double station, double edge) const {
    return axes * (binding(side) + foot_axes(side) * glm::dvec3(station, 0, edge));
}

std::optional<SkiContact> sweep_skis(const hill::HillProfile& profile, glm::dvec3 from, glm::dvec3 to,
                                      const JumperPose& start, const JumperPose& end) {
    const SkiRig a(start), b(end);
    std::optional<SkiContact> earliest;
    for (double side : ski_sides) {
        for (double station : ski_stations) {
            for (double edge : {0., -half_width, half_width}) {
                const auto p = a.offset(side, station, edge), q = b.offset(side, station, edge);
                const auto hit = profile.sweep_contact(from + p, to + q);
                if (!hit || (earliest && hit->fraction >= earliest->hit.fraction)) continue;
                // Interpolate the same segment as the Hermite sweep. Rebuilding the
                // rotated offset here would move the scoring point during rotation.
                earliest = SkiContact{*hit, p + hit->fraction * (q - p), ski_index(side), station, edge};
            }
        }
    }
    return earliest;
}

std::optional<LandingPrediction> predict_landing(const hill::HillProfile& profile,
        glm::dvec3 position, glm::dvec3 velocity, glm::dvec3 acceleration, const JumperPose& pose) {
    // Freeze the current ski orientations and loads over a short ballistic
    // forecast. Recompute next tick, without advancing the authoritative rig.
    constexpr int segments = 6;
    constexpr double dt = prediction_horizon / segments;
    auto from = position;
    for (int i = 1; i <= segments; ++i) {
        const double t = i * dt;
        const auto to = position + t * (velocity + .5 * (t + fixed_dt) * acceleration);
        if (const auto hit = sweep_skis(profile, from, to, pose, pose)) {
            const double seconds = (i - 1 + hit->hit.fraction) * dt;
            const auto& n = hit->hit.normal;
            const double speed = -glm::dot(velocity + seconds * acceleration, n);
            return LandingPrediction{seconds, hit->hit.position, n, std::max(0., speed), hit->ski};
        }
        from = to;
    }
    return std::nullopt;
}

double ski_support(const hill::HillProfile& profile, glm::dvec3 position, const JumperPose& pose) {
    const SkiRig rig(pose);
    double lift = 0;
    // The snow height depends only on x. For each x the lowest point of
    // the rigid running surface lies on the perimeter, even under bank.
    for (double side : ski_sides) {
        const auto origin = position + rig.axes * rig.binding(side);
        const auto foot = rig.axes * rig.foot_axes(side);
        const auto tail = origin + foot[0] * ski_stations.front();
        const auto tip = origin + foot[0] * ski_stations.back();
        const auto edge = foot[2] * half_width;
        const std::array corners{tail-edge, tip-edge, tip+edge, tail+edge};
        auto start = corners.back();
        for (const auto& end : corners) {
            for (const auto* section : {&profile.inrun(), &profile.landing(), &profile.outrun()}) {
                if (std::min(start.x, end.x) > section->max_x() ||
                    std::max(start.x, end.x) < section->min_x()) continue;
                lift = std::max(lift, section->support_lift(start, end));
            }
            start = end;
        }
    }
    return lift;
}

} // namespace ski::sim::physics
