#include "ski_sim/physics/jump_sim.hpp"

#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace ski::sim::physics {

namespace {
constexpr double gravity = 9.81;
constexpr double hard_impact_mps = 8.0;
constexpr double unsafe_pitch_radians = 0.70;
constexpr double unsafe_bank_radians = 0.28;
constexpr double minimum_landing_lead_seconds = 0.08;
constexpr double telemark_max_pitch = 0.40;
constexpr double telemark_max_impact_mps = 6.0;
void validate_controls(const JumpInput& input) {
    if (!std::isfinite(input.pitch) || !std::isfinite(input.balance) || !std::isfinite(input.skiSpread))
        throw std::invalid_argument("Jump controls must be finite");
}

constexpr double max_bank = 0.30; // radians
constexpr double ski_half_length = 1.225;
constexpr double fall_animation_seconds = 1.20;
double approach(double value, double target, double rate, double dt) {
    return value + std::clamp(target - value, -rate * dt, rate * dt);
}

glm::dvec3 boot_offset(const JumperPose& pose, double side) {
    return {side * .5 * pose.footStagger, 0.0, side * .14};
}

glm::dvec3 ski_tip_offset(const JumperPose& pose, double side, double tip) {
    const double distance = tip * ski_half_length;
    const double spread = side * pose.skiSpread;
    return {distance * std::cos(pose.skiPitch) * std::cos(spread),
            distance * std::sin(pose.skiPitch),
            distance * std::cos(pose.skiPitch) * std::sin(spread)};
}

double surface_height(const hill::HillProfile& profile, double x) {
    return x < 0 ? profile.inrun().sample(x).y : profile.sample_height(x);
}

glm::dvec3 surface_normal(const hill::HillProfile& profile, double x) {
    const double slope = x < 0 ? profile.inrun().sample(x).slope :
        (x <= profile.landing().max_x() ? profile.landing().sample(x).slope :
                                         profile.outrun().sample(x).slope);
    const double length = std::hypot(1.0, slope);
    return {-slope / length, 1.0 / length, 0.0};
}
}

std::string_view state_name(JumpState state) noexcept {
    switch (state) {
    case JumpState::OnGate: return "OnGate";
    case JumpState::Inrun: return "Inrun";
    case JumpState::Takeoff: return "Takeoff";
    case JumpState::Flight: return "Flight";
    case JumpState::Landing: return "Landing";
    case JumpState::Outrun: return "Outrun";
    case JumpState::Finished: return "Finished";
    case JumpState::Fall: return "Fall";
    case JumpState::Cancelled: return "Cancelled";
    }
    return "Unknown";
}

bool terminal(JumpState state) noexcept {
    return state == JumpState::Finished || state == JumpState::Fall || state == JumpState::Cancelled;
}

std::string_view landing_name(LandingStyle style) noexcept {
    switch (style) {
    case LandingStyle::Telemark: return "Telemark";
    case LandingStyle::Parallel: return "Parallel";
    case LandingStyle::Fall: return "Fall";
    }
    return "Unknown";
}

JumpSimulation::JumpSimulation(const hill::HillDefinition& definition, JumpConfig config)
    : profile_(definition), config_(config) {
    if (definition.reference) {
        fall_line_x_ = definition.reference->fallLineX;
        measurement_range_ = definition.reference->measurementRangeMeters;
        if (fall_line_x_) fall_line_status_ = FallLineStatus::BeforeOrOn;
    }
    if (!std::isfinite(config_.massKg) || config_.massKg <= 0 ||
        !std::isfinite(config_.skiFriction) || config_.skiFriction < 0 ||
        !std::isfinite(config_.dragAreaM2) || config_.dragAreaM2 < 0 ||
        !std::isfinite(config_.takeoffSkill) || config_.takeoffSkill < 0 || config_.takeoffSkill > 100 ||
        !std::isfinite(config_.windMps.x) || !std::isfinite(config_.windMps.y) || !std::isfinite(config_.windMps.z) ||
        config_.landingTicks == 0 || config_.outrunTicks == 0)
        throw std::invalid_argument("Invalid jump simulation configuration");
    const auto gate = std::ranges::find_if(definition.gates, [this](const auto& candidate) {
        return candidate.number == config_.gateNumber;
    });
    if (gate == definition.gates.end()) throw std::invalid_argument("Selected start gate does not exist");
    inrun_s_ = gate->sInrunMeters;
    const auto gate_position = profile_.inrun().sample(profile_.inrun_x_at_s(inrun_s_));
    pose_.skiPitch = std::atan(gate_position.slope);
    position_ = {gate_position.x, gate_position.y, 0.0};
    events_.push_back({0, JumpEventType::Enter, JumpState::OnGate, JumpState::OnGate});
    publish_snapshot();
    previous_.emplace(*current_);
}

void JumpSimulation::publish_snapshot() {
    current_.emplace(JumpSnapshot{tick_, tick_ * fixed_dt, state_, position_, velocity_, pitch_, balance_, pose_});
}

void JumpSimulation::transition(JumpState next) {
    if (next == state_) return;
    const auto previous = state_;
    events_.push_back({tick_, JumpEventType::Exit, previous, next});
    events_.push_back({tick_, JumpEventType::Enter, previous, next});
    state_ = next;
    state_ticks_ = 0;
    if (next == JumpState::Fall && previous != JumpState::Fall) {
        position_.x = std::clamp(position_.x, profile_.inrun().min_x(), profile_.outrun().max_x());
        const double ground_x = std::clamp(position_.x, profile_.landing().min_x(), profile_.outrun().max_x());
        const auto normal = profile_.sample_normal(ground_x);
        const glm::dvec3 tangent{normal.y, -normal.x, 0};
        ground_speed_ = std::max(0.0, glm::dot(velocity_, tangent));
        fall_settled_ = false;
        pose_.fallProgress = 0.0;
        const double direction = std::abs(pose_.bank) > .01 ? pose_.bank :
                                 (std::abs(balance_) > .01 ? balance_ : velocity_.z);
        fall_roll_ = direction < 0 ? -1.35 : 1.35;
    }
    if (next == JumpState::Landing || next == JumpState::Fall) {
        const double impact = landing_result_ ? landing_result_->normalSpeedMps : 4.0;
        pose_.impactCompression = std::clamp(impact / 8.0, 0.0, 1.0);
    }
    if (next == JumpState::Finished || next == JumpState::Cancelled)
        velocity_ = {0.0, 0.0, 0.0};
}

std::optional<double> JumpSimulation::estimated_time_to_lip() const noexcept {
    if (state_ != JumpState::Inrun || inrun_speed_ <= 0.0) return std::nullopt;
    return (profile_.inrun_length() - inrun_s_) / inrun_speed_;
}

bool JumpSimulation::show_takeoff_cue(bool easy) const noexcept {
    const auto lead = estimated_time_to_lip();
    return easy && !takeoff_press_time_ && lead && *lead <= 2.0 * ideal_lead_seconds;
}

void JumpSimulation::update_pose() {
    const bool airborne = state_ == JumpState::Takeoff || state_ == JumpState::Flight;
    const double lean_target = airborne ? pitch_ : 0.0;
    update_joint(pose_.bodyLean, lean_target, {70., 16., -1., 1., 3.5}, fixed_dt);
    update_joint(pose_.hip, airborne ? .45 * pose_.bodyLean.angle : 0.,
                 {65., 15., -.8, .8, 3.}, fixed_dt);
    update_joint(pose_.knee, .16 * (1. - pose_.bodyLean.angle) + .45 * pose_.impactCompression,
                 {80., 17., 0., .9, 4.}, fixed_dt);
    update_joint(pose_.neck, airborne ? -.18 * pose_.bodyLean.angle : 0.,
                 {55., 14., -.45, .45, 2.5}, fixed_dt);
    update_joint(pose_.arm, airborne ? .22 * pose_.bodyLean.angle + .15 * (1. - pose_.extension) : 0.,
                 {60., 15., -.7, .7, 3.}, fixed_dt);
    if (state_ == JumpState::Fall) {
        pose_.fallProgress = std::min(1.0, pose_.fallProgress + fixed_dt / fall_animation_seconds);
        pose_.extension = approach(pose_.extension, .12, 4.0, fixed_dt);
        pose_.skiSpread = approach(pose_.skiSpread, .03, 2.0, fixed_dt);
        pose_.footStagger = approach(pose_.footStagger, 0.0, 3.0, fixed_dt);
        pose_.bank = approach(pose_.bank, fall_roll_, 2.2, fixed_dt);
        const auto normal = surface_normal(profile_, position_.x);
        pose_.skiPitch = approach(pose_.skiPitch, std::atan2(-normal.x, normal.y), 5.0, fixed_dt);
        pose_.impactCompression = approach(pose_.impactCompression, 0.0, 2.5, fixed_dt);
        return;
    }
    pose_.fallProgress = 0.0;
    pose_.impactCompression = approach(pose_.impactCompression, 0.0, 2.0, fixed_dt);
    const bool preparing_landing = airborne && landing_press_time_.has_value();
    const auto lead = estimated_time_to_lip();
    const bool extending = takeoff_press_time_ && lead && *lead <= 2.0 * ideal_lead_seconds &&
                           tick_ * fixed_dt - *takeoff_press_time_ <= 2.0 * ideal_lead_seconds;
    double target_extension = 0.0;
    if (extending || airborne) target_extension = 1.0;
    if (preparing_landing) target_extension = parallel_landing_ ? .48 : .35;
    if (state_ == JumpState::Landing || state_ == JumpState::Outrun || state_ == JumpState::Finished)
        target_extension = 0.45 - .25 * pose_.impactCompression;
    pose_.extension = approach(pose_.extension, target_extension, 5.0, fixed_dt);
    const bool stagger = preparing_landing ? !parallel_landing_ :
                         state_ == JumpState::Landing && landing_result_->style == LandingStyle::Telemark;
    const double stagger_distance = reverse_telemark_ ? -0.30 : 0.30;
    pose_.footStagger = approach(pose_.footStagger, stagger ? stagger_distance : 0.0, 2.0, fixed_dt);
    if (preparing_landing) {
        pose_.skiSpread = approach(pose_.skiSpread, 0.0, 2.4, fixed_dt);
        pose_.bank = approach(pose_.bank, max_bank * balance_, 3.0, fixed_dt);
        const auto normal = profile_.sample_normal(position_.x);
        const double landing_pitch = std::clamp(std::atan2(-normal.x, normal.y) + .85 * pitch_, -1.50, 1.50);
        pose_.skiPitch = approach(pose_.skiPitch, landing_pitch, 3.5, fixed_dt);
    } else if (!airborne) {
        pose_.skiSpread = approach(pose_.skiSpread, 0, 0.8, fixed_dt);
        pose_.bank = approach(pose_.bank, 0, 1.8, fixed_dt);
    }
    if (state_ == JumpState::Inrun)
        pose_.skiPitch = profile_.inrun().angle_radians(position_.x);
    else if (state_ == JumpState::Landing || state_ == JumpState::Outrun) {
        const auto normal = profile_.sample_normal(position_.x);
        pose_.skiPitch = approach(pose_.skiPitch, std::atan2(-normal.x, normal.y), 4.0, fixed_dt);
    }
}

void JumpSimulation::advance_inrun() {
    const auto& track = profile_.inrun();
    const double slope = track.sample(position_.x).slope;
    const double cos_angle = 1.0 / std::hypot(1.0, slope);
    const double drag = 0.5 * air_density * config_.dragAreaM2 * inrun_speed_ * inrun_speed_;
    const double acceleration = gravity * cos_angle * (-slope - config_.skiFriction) - drag / config_.massKg;
    const double next_speed = std::max(0.0, inrun_speed_ + acceleration * fixed_dt);
    const double remaining = profile_.inrun_length() - inrun_s_;
    const bool crosses_lip = next_speed * fixed_dt >= remaining;
    double track_time = fixed_dt;
    if (crosses_lip) {
        // Solve remaining = (v + a*t) * t using the same semi-implicit step.
        // The rationalized root also handles constant speed.
        const double discriminant = inrun_speed_ * inrun_speed_ + 4.0 * acceleration * remaining;
        track_time = remaining == 0.0 ? 0.0 : std::min(fixed_dt, 2.0 * remaining /
            (inrun_speed_ + std::sqrt(std::max(0.0, discriminant))));
        inrun_speed_ = std::max(0.0, inrun_speed_ + acceleration * track_time);
        inrun_s_ = profile_.inrun_length();
    } else {
        inrun_speed_ = next_speed;
        inrun_s_ += inrun_speed_ * fixed_dt;
    }

    const auto point = track.sample(profile_.inrun_x_at_s(inrun_s_));
    position_ = {point.x, point.y, 0.0};
    const double vx = inrun_speed_ / std::hypot(1.0, point.slope);
    velocity_ = {vx, vx * point.slope, 0.0};
    if (!crosses_lip) return;
    lip_speed_kmh_ = 3.6 * inrun_speed_;
    if (takeoff_press_time_) {
        const double lip_time = (tick_ - 1) * fixed_dt + track_time;
        const double error = *takeoff_press_time_ - (lip_time - ideal_lead_seconds);
        const double quality = std::max(0.0, 1.0 - std::abs(error) / ideal_lead_seconds);
        apply_takeoff(point.slope, quality, error);
    }
    transition(JumpState::Takeoff);
    advance_flight(fixed_dt - track_time);
}

void JumpSimulation::apply_takeoff(double slope, double quality, std::optional<double> timing_error) {
    const bool single = takeoff_foot_ != TakeoffFoot::Both;
    const double impulse = (180.0 + 1.1 * config_.takeoffSkill) * quality * (single ? .70 : 1.0);
    takeoff_result_ = TakeoffResult{timing_error, impulse, takeoff_foot_};
    const double side = takeoff_foot_ == TakeoffFoot::Left ? -1.0 : 1.0;
    // Tilt the push towards the loaded ski. Positive z is the jumper's right.
    const double tilt = single ? side * .30 : 0.;
    const double speed = std::min(max_flight_speed, impulse / config_.massKg);
    const double vy = speed * std::cos(tilt) / std::hypot(1.0, slope);
    velocity_ += glm::dvec3{-slope * vy, vy, speed * std::sin(tilt)};
    takeoff_bank_bias_ = single ? side * .22 * quality : 0.;
    pose_.bank = takeoff_bank_bias_;
}

std::optional<JumpSimulation::SkiContact> JumpSimulation::ski_contact(
    glm::dvec3 from, glm::dvec3 to, const JumperPose& from_pose,
    const JumperPose& to_pose) const {
    std::optional<SkiContact> earliest;
    for (const double side : {-1.0, 1.0}) {
        for (const double tip : {-1.0, 1.0}) {
            const auto from_offset = boot_offset(from_pose, side) + ski_tip_offset(from_pose, side, tip);
            const auto to_offset = boot_offset(to_pose, side) + ski_tip_offset(to_pose, side, tip);
            const auto hit = profile_.sweep_contact(from + from_offset, to + to_offset);
            if (!hit || (earliest && hit->fraction >= earliest->hit.fraction)) continue;
            JumperPose contact_pose = from_pose;
            contact_pose.skiPitch = std::lerp(from_pose.skiPitch, to_pose.skiPitch, hit->fraction);
            contact_pose.skiSpread = std::lerp(from_pose.skiSpread, to_pose.skiSpread, hit->fraction);
            contact_pose.footStagger = std::lerp(from_pose.footStagger, to_pose.footStagger, hit->fraction);
            earliest = SkiContact{*hit, boot_offset(contact_pose, side) + ski_tip_offset(contact_pose, side, tip)};
        }
    }
    return earliest;
}

void JumpSimulation::advance_flight(double dt) {
    velocity_ = limit_flight_speed(velocity_);
    const auto relative_velocity = velocity_ - config_.windMps;
    const auto initial_pose = pose_;
    const double path_pitch = std::atan2(relative_velocity.y, relative_velocity.x);
    const double target_pitch = std::clamp(path_pitch + .28 + .85 * pitch_, -1.50, 1.50);
    pose_.skiPitch = approach(pose_.skiPitch, target_pitch, 1.8, dt);
    pose_.skiSpread = approach(pose_.skiSpread, .5 * max_ski_spread * (1.0 + spread_input_), .8, dt);
    const double target_bank = std::clamp(max_bank * balance_ + takeoff_bank_bias_, -max_bank, max_bank);
    pose_.bank = std::lerp(pose_.bank, target_bank, -std::expm1(-5.0 * dt));
    takeoff_bank_bias_ *= std::exp(-1.25 * dt);

    flight_loads_ = flight_loads(relative_velocity, pose_.skiPitch, pose_.skiSpread, pose_.bank);
    const auto force = flight_loads_.lift + flight_loads_.drag;
    // Bound acceleration even for an extremely small configured mass.
    auto acceleration = force / std::max(config_.massKg, std::hypot(force.x, force.y, force.z) / 120.0);
    acceleration.y -= gravity;
    acceleration.z -= 2.5 * velocity_.z;
    const auto initial_velocity = velocity_;
    velocity_ = limit_flight_speed(velocity_ + acceleration * dt);
    const auto next = position_ + velocity_ * dt;
    if (position_.x < profile_.inrun().max_x()) {
        auto from = position_;
        // Exclude the separating contact at launch from the descending sweep.
        if (state_ == JumpState::Takeoff) from.y += 1e-7;
        if (const auto hit = profile_.inrun().sweep_contact(from, next)) {
            position_ = hit->position;
            transition(JumpState::Fall);
            return;
        }
        const double lip_x = profile_.inrun().max_x();
        if (next.x >= lip_x) {
            const double fraction = (lip_x - position_.x) / (next.x - position_.x);
            lip_speed_kmh_ = 3.6 * glm::length(initial_velocity + fraction * (velocity_ - initial_velocity));
        }
    }
    if (const auto contact = ski_contact(position_, next, initial_pose, pose_)) {
        if (state_ == JumpState::Takeoff) transition(JumpState::Flight);
        const double remaining = (1.0 - contact->hit.fraction) * dt;
        velocity_ = initial_velocity + contact->hit.fraction * (velocity_ - initial_velocity);
        pose_.skiPitch = std::lerp(initial_pose.skiPitch, pose_.skiPitch, contact->hit.fraction);
        pose_.skiSpread = std::lerp(initial_pose.skiSpread, pose_.skiSpread, contact->hit.fraction);
        pose_.bank = std::lerp(initial_pose.bank, pose_.bank, contact->hit.fraction);
        touch_down(contact->hit, tick_ * fixed_dt - remaining, contact->center_offset);
        if (state_ == JumpState::Landing) advance_ground(remaining);
    } else {
        position_ = next;
        const double ground_x = std::clamp(next.x, profile_.landing().min_x(), profile_.outrun().max_x());
        if (next.x > profile_.outrun().max_x() || next.y < profile_.sample_height(ground_x))
            transition(JumpState::Fall); // Left the authored surface without a landing contact.
    }
}

void JumpSimulation::touch_down(const hill::HillContact& contact, double time, glm::dvec3 contact_offset) {
    position_ = contact.position - contact_offset;
    position_.x = std::clamp(position_.x, profile_.landing().min_x(), profile_.outrun().max_x());
    const auto n = contact.normal;
    const glm::dvec3 tangent{n.y, -n.x, 0};
    LandingResult result{};
    result.timeSeconds = time;
    result.position = position_;
    result.contactPosition = contact.position;
    result.normalSpeedMps = std::max(0.0, -glm::dot(velocity_, n));
    result.pitchErrorRadians = pose_.skiPitch - std::atan2(tangent.y, tangent.x);
    if (landing_press_time_ && !parallel_landing_) result.telemarkLeadSeconds = time - *landing_press_time_;
    if (profile_.has_distance_calibration()) {
        const double distance = profile_.distance_at_contact(position_.x);
        result.rawDistanceMeters = distance;
        result.distanceMeters = std::floor(2.0 * distance) / 2.0;
        if (measurement_range_) {
            result.inMeasurementRange = *result.distanceMeters >= measurement_range_->minMeters &&
                                        *result.distanceMeters <= measurement_range_->maxMeters;
        }
    }
    const double pitch_error = std::abs(result.pitchErrorRadians);
    const bool prepared = landing_press_time_ && time - *landing_press_time_ >= minimum_landing_lead_seconds;
    if (!prepared || result.normalSpeedMps > hard_impact_mps || pitch_error > unsafe_pitch_radians ||
        std::abs(pose_.bank) > unsafe_bank_radians) {
        result.style = LandingStyle::Fall;
    } else if (parallel_landing_) {
        result.style = LandingStyle::Parallel;
    } else if (pitch_error <= telemark_max_pitch && result.normalSpeedMps <= telemark_max_impact_mps) {
        result.style = LandingStyle::Telemark;
    } else {
        result.style = LandingStyle::Fall;
    }
    landing_result_ = result;
    ground_speed_ = std::max(0.0, glm::dot(velocity_, tangent));
    velocity_ = tangent * ground_speed_;
    transition(result.style == LandingStyle::Fall ? JumpState::Fall : JumpState::Landing);
}

void JumpSimulation::advance_ground(double dt) {
    // Glide along the surface, then brake to a stop at the end of the outrun.
    // The verified judging line is independent of this motion.
    const auto normal = profile_.sample_normal(position_.x);
    const double room = profile_.outrun().max_x() - position_.x;
    const double initial_vx = ground_speed_ * normal.y;
    if (position_.x >= profile_.outrun().min_x() && brake_deceleration_ == 0.0 &&
        room > 0 && room <= 0.5 * initial_vx * config_.outrunTicks * fixed_dt) {
        brake_deceleration_ = 0.5 * initial_vx * initial_vx / room;
    }
    const double next_vx = std::max(0.0, initial_vx - brake_deceleration_ * dt);
    const double travel_time = brake_deceleration_ > 0 ? std::min(dt, initial_vx / brake_deceleration_) : dt;
    const double dx = 0.5 * (initial_vx + next_vx) * travel_time;
    position_.x = std::min(position_.x + dx, profile_.outrun().max_x());
    const auto& section = position_.x < profile_.outrun().min_x() ? profile_.landing() : profile_.outrun();
    const auto point = section.sample(position_.x);
    position_.y = point.y;
    const double tangent_length = std::hypot(1.0, point.slope);
    if (brake_deceleration_ > 0) ground_speed_ = next_vx * tangent_length;
    if (position_.x >= profile_.outrun().max_x()) ground_speed_ = 0;
    const double vx = ground_speed_ / tangent_length;
    velocity_ = {vx, vx * point.slope, 0};
    if (std::abs(position_.z) > point.width * 0.5) transition(JumpState::Fall);
    else if (state_ == JumpState::Outrun && ground_speed_ == 0)
        transition(JumpState::Finished);
}

void JumpSimulation::advance_fall(double dt) {
    if (fall_settled_) return;
    position_.x = std::clamp(position_.x, profile_.inrun().min_x(), profile_.outrun().max_x());
    const auto normal = surface_normal(profile_, position_.x);
    const double tangent_length = std::hypot(1.0, -normal.x / normal.y);
    const double initial_speed = ground_speed_;
    ground_speed_ = std::max(0.0, ground_speed_ - 4.5 * tangent_length * dt);
    const double travel = .5 * (initial_speed + ground_speed_) / tangent_length * dt;
    position_.x = std::min(position_.x + travel, profile_.outrun().max_x());
    position_.y = surface_height(profile_, position_.x);
    if (position_.x >= profile_.outrun().max_x()) ground_speed_ = 0.0;
    const auto section_normal = surface_normal(profile_, position_.x);
    const double vx = ground_speed_ * section_normal.y;
    velocity_ = {vx, -vx * section_normal.x / section_normal.y, 0.0};
    if (fall_line_x_ && position_.x > *fall_line_x_) fall_line_status_ = FallLineStatus::Passed;
    if (ground_speed_ == 0.0 && pose_.fallProgress >= 1.0) {
        fall_settled_ = true;
        velocity_ = {0.0, 0.0, 0.0};
    }
}

void JumpSimulation::advance_tick(const JumpInput& input) {
    if (state_ == JumpState::Fall && !fall_settled_) {
        ++tick_;
        input_log_.push_back({tick_, state_, input});
        previous_.emplace(*current_);
        advance_fall(fixed_dt);
        update_pose();
        publish_snapshot();
        return;
    }
    if (terminal(state_)) return;
    validate_controls(input);
    ++tick_;
    input_log_.push_back({tick_, state_, input});
    previous_.emplace(*current_);
    pitch_ = std::clamp(input.pitch, -1.0, 1.0);
    balance_ = std::clamp(input.balance, -1.0, 1.0);
    spread_input_ = std::clamp(input.skiSpread, -1.0, 1.0);
    if (input.cancel) {
        transition(JumpState::Cancelled);
        publish_snapshot();
        return;
    }

    const bool attempt = state_ == JumpState::Inrun && input.takeoff && !takeoff_held_ && !takeoff_press_time_;
    if (attempt) {
        takeoff_press_time_ = (tick_ - 1) * fixed_dt;
        takeoff_foot_ = input.takeoffFoot;
    }
    takeoff_held_ = input.takeoff;
    if (state_ == JumpState::Flight || state_ == JumpState::Takeoff) {
        if (input.parallelLanding && !parallel_landing_) {
            parallel_landing_ = true;
            landing_press_time_ = (tick_ - 1) * fixed_dt;
        } else if (input.telemark && !telemark_held_ && !landing_press_time_) {
            landing_press_time_ = (tick_ - 1) * fixed_dt;
            reverse_telemark_ = input.reverseTelemark;
        }
    }
    telemark_held_ = input.telemark;
    switch (state_) {
    case JumpState::OnGate:
        if (input.start) transition(JumpState::Inrun);
        break;
    case JumpState::Inrun:
        if (attempt && estimated_time_to_lip().value_or(std::numeric_limits<double>::infinity()) > 2.0 * ideal_lead_seconds) {
            apply_takeoff(profile_.inrun().sample(position_.x).slope, 1.0, std::nullopt);
            transition(JumpState::Takeoff);
            advance_flight(fixed_dt);
        } else {
            advance_inrun();
        }
        break;
    case JumpState::Takeoff:
        transition(JumpState::Flight);
        [[fallthrough]];
    case JumpState::Flight:
        advance_flight(fixed_dt);
        break;
    case JumpState::Landing:
    case JumpState::Outrun:
        if (std::abs(balance_) > 0.95) {
            transition(JumpState::Fall);
            break;
        }
        if (state_ == JumpState::Landing && ++state_ticks_ >= config_.landingTicks)
            transition(JumpState::Outrun);
        advance_ground(fixed_dt);
        break;
    case JumpState::Finished:
    case JumpState::Fall:
    case JumpState::Cancelled:
        break;
    }
    if (fall_line_x_ && position_.x > *fall_line_x_) fall_line_status_ = FallLineStatus::Passed;
    update_pose();
    publish_snapshot();
}

void JumpSimulation::advance_frame(double frame_time, const JumpInput& input) {
    if (!std::isfinite(frame_time)) throw std::invalid_argument("Frame time must be finite");
    if (!terminal(state_)) validate_controls(input);
    accumulator_ += std::clamp(frame_time, 0.0, max_frame_time);
    std::uint32_t substeps = 0;
    while (accumulator_ + 1e-12 >= fixed_dt && substeps < max_frame_substeps) {
        advance_tick(input);
        accumulator_ -= fixed_dt;
        if (accumulator_ < 0 && accumulator_ > -1e-12) accumulator_ = 0.0;
        ++substeps;
    }
    if (substeps == max_frame_substeps && accumulator_ >= fixed_dt)
        accumulator_ = std::fmod(accumulator_, fixed_dt);
}

JumpSnapshot JumpSimulation::interpolated(double alpha) const noexcept {
    if (!(alpha >= 0.0)) alpha = 0.0;
    if (alpha > 1.0) alpha = 1.0;
    const auto& a = *previous_;
    const auto& b = *current_;
    const auto interpolate = [alpha](const auto& x, const auto& y) { return x + (y - x) * alpha; };
    const auto joint = [&](const JointState& x, const JointState& y) {
        return JointState{interpolate(x.angle, y.angle), interpolate(x.angularVelocity, y.angularVelocity)};
    };
    return JumpSnapshot{b.tick, std::lerp(a.time, b.time, alpha), b.state,
                        interpolate(a.position, b.position), interpolate(a.velocity, b.velocity),
                        std::lerp(a.pitch, b.pitch, alpha), std::lerp(a.balance, b.balance, alpha),
                        {std::lerp(a.pose.extension, b.pose.extension, alpha),
                         std::lerp(a.pose.skiPitch, b.pose.skiPitch, alpha),
                         std::lerp(a.pose.skiSpread, b.pose.skiSpread, alpha),
                         std::lerp(a.pose.bank, b.pose.bank, alpha),
                         std::lerp(a.pose.footStagger, b.pose.footStagger, alpha),
                         std::lerp(a.pose.fallProgress, b.pose.fallProgress, alpha),
                         std::lerp(a.pose.impactCompression, b.pose.impactCompression, alpha),
                         joint(a.pose.bodyLean, b.pose.bodyLean), joint(a.pose.hip, b.pose.hip),
                         joint(a.pose.knee, b.pose.knee), joint(a.pose.neck, b.pose.neck),
                         joint(a.pose.arm, b.pose.arm)}};
}

} // namespace ski::sim::physics
