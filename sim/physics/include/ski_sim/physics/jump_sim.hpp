#pragma once

#include "ski_sim/hill/hill_profile.hpp"
#include "ski_sim/physics/aerodynamics.hpp"
#include "ski_sim/physics/joint_dynamics.hpp"
#include "ski_sim/physics/wind.hpp"

#include <glm/vec3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ski::sim::physics {

inline constexpr double fixed_dt = 1.0 / 120.0;
inline constexpr double max_frame_time = 0.25;
inline constexpr std::uint32_t max_frame_substeps = 30;

enum class JumpState {
    OnGate,
    Inrun,
    Takeoff,
    Flight,
    Landing,
    Outrun,
    Finished,
    Fall,
    Cancelled,
};

[[nodiscard]] std::string_view state_name(JumpState state) noexcept;
[[nodiscard]] bool terminal(JumpState state) noexcept;

enum class TakeoffFoot { Both, Left, Right };

struct JumpInput {
    bool start = false;
    bool telemark = false;
    bool cancel = false;
    double pitch = 0.0;
    double balance = 0.0;
    bool takeoff = false;
    double skiSpread = 0.0; // -1 parallel, 0 neutral V, +1 widest V
    bool parallelLanding = false;
    bool reverseTelemark = false;
    TakeoffFoot takeoffFoot = TakeoffFoot::Both;
};

struct TickInput {
    std::uint64_t tick = 0;
    JumpState state = JumpState::OnGate;
    JumpInput input;
    std::optional<WindSample> wind{};
};

enum class JumpEventType { Enter, Exit };

struct JumpStateEvent {
    std::uint64_t tick = 0;
    JumpEventType type = JumpEventType::Enter;
    JumpState from = JumpState::OnGate;
    JumpState to = JumpState::OnGate;
    bool operator==(const JumpStateEvent&) const = default;
};

// Rotations relative to the binding frame. Yaw opens the left ski toward
// negative Z and the right toward positive Z. Units are radians and rad/s.
struct SkiState {
    JointState pitch{}, yaw{}, roll{};
};

struct JumperPose {
    double extension{}; // 0 = crouch, 1 = extended
    double skiPitch{};  // binding frame pitch (positive tips up)
    double skiSpread{}; // commanded V half-angle in radians
    double bank{}; // binding frame roll in radians
    double footStagger{}; // fore-aft distance between boots in metres
    double fallProgress{}; // 0 = just fallen, 1 = settled on the snow
    double impactCompression{}; // current stroke as a fraction of maximum travel
    JointState bodyLean{}; // normalized player-controlled lean, not a direct root rotation
    JointState hip{}; // radians about the local lateral axis
    JointState knee{}; // radians of flexion shared by the two existing shin chains
    JointState neck{}; // radians of compensated head pitch
    JointState arm{}; // radians for the existing upper-arm chains
    JointState flightBlend{}; // 0 = takeoff stance, 1 = laid out over skis
    double skiYaw{}; // heading in the horizontal plane
    double supportLift{}; // vertical clearance outside the scoring reference
    std::array<SkiState, 2> skis{}; // left, right
    double landingBlend{}; // 0 = free flight, 1 = braced for contact
    double legReserve{}; // extra extension in metres for the predicted impact
};

[[nodiscard]] double torso_angle(const JumperPose& pose) noexcept;

enum class LandingStyle { Telemark, Parallel, Fall };
[[nodiscard]] std::string_view landing_name(LandingStyle style) noexcept;
enum class FallLineStatus { Unverified, BeforeOrOn, Passed };

struct LandingPrediction {
    double seconds; // relative to the current snapshot
    glm::dvec3 contactPosition, normal;
    double normalSpeedMps;
    std::size_t ski;
};

struct LandingResult {
    LandingStyle style;
    glm::dvec3 position;
    glm::dvec3 contactPosition;
    double timeSeconds;
    double normalSpeedMps;
    double pitchErrorRadians;
    std::optional<double> telemarkLeadSeconds;
    std::optional<double> rawDistanceMeters;
    std::optional<double> distanceMeters;
    std::optional<bool> inMeasurementRange; // Empty if distance or official coverage is unknown.
    double ankleLeadMeters{}; // right minus left, along the slope
    double availableTravelMeters{};
    double requiredTravelMeters{};
    double maxOpeningRadians{};
    std::size_t contactSki{};
    double stationMeters{}; // distance from binding, positive toward tip
    double edgeMeters{};
};

inline constexpr double ideal_lead_seconds = 0.12;
struct TakeoffResult {
    std::optional<double> timingErrorSeconds; // Lip-timed attempts only. Positive means late.
    double impulseNs;
    TakeoffFoot foot = TakeoffFoot::Both;
};

struct JumpSnapshot {
    const std::uint64_t tick;
    const double time;
    const JumpState state;
    const glm::dvec3 position;
    const glm::dvec3 velocity;
    const double pitch;
    const double balance;
    const JumperPose pose;
};

struct JumpConfig {
    int gateNumber = 1;
    double skiFriction = 0.03; // Sliding friction coefficient on the inrun.
    double massKg = 75.0; // Athlete and equipment.
    double dragAreaM2 = 0.20; // Effective drag area Cd * A in still air.
    std::uint32_t landingTicks = 24;
    std::uint32_t outrunTicks = 240; // nominal braking duration
    double takeoffSkill = 70.0; // 0..100
    glm::dvec3 windMps{0}; // downhill, up, across the hill
    Weather weather{};
    AeroSettings aero{};
    std::string profileId = "standard";
    std::uint32_t profileRevision = 1;
};

struct SkiContact;

class JumpSimulation {
public:
    explicit JumpSimulation(const hill::HillDefinition& definition,
                            JumpConfig config = {});

    void advance_tick(const JumpInput& input);
    void advance_frame(double frame_time, const JumpInput& input);

    [[nodiscard]] const JumpSnapshot& snapshot() const noexcept { return *current_; }
    [[nodiscard]] JumpSnapshot interpolated(double alpha) const noexcept;
    [[nodiscard]] double interpolation_alpha() const noexcept { return accumulator_ / fixed_dt; }
    [[nodiscard]] std::optional<double> lip_speed_kmh() const noexcept { return lip_speed_kmh_; }
    [[nodiscard]] std::optional<double> estimated_time_to_lip() const noexcept;
    [[nodiscard]] bool show_takeoff_cue(bool easy) const noexcept;
    [[nodiscard]] const std::optional<TakeoffResult>& takeoff_result() const noexcept { return takeoff_result_; }
    [[nodiscard]] const FlightLoads& last_flight_loads() const noexcept { return flight_loads_; }
    [[nodiscard]] const WindMeasurement& wind_measurement() const noexcept { return measurement_; }
    [[nodiscard]] glm::dvec3 local_wind() const noexcept { return local_wind_; }
    [[nodiscard]] const std::optional<LandingPrediction>& predicted_landing() const noexcept { return prediction_; }
    [[nodiscard]] bool preparing_landing() const noexcept { return landing_press_time_.has_value(); }
    [[nodiscard]] const std::optional<LandingResult>& landing_result() const noexcept { return landing_result_; }
    [[nodiscard]] FallLineStatus fall_line_status() const noexcept { return fall_line_status_; }
    [[nodiscard]] bool fall_settled() const noexcept { return fall_settled_; }
    [[nodiscard]] const hill::HillProfile& profile() const noexcept { return profile_; }
    [[nodiscard]] const std::vector<TickInput>& input_log() const noexcept { return input_log_; }
    [[nodiscard]] const std::vector<JumpStateEvent>& events() const noexcept { return events_; }

private:
    friend class JumpRun;
    [[nodiscard]] std::uint32_t frame_steps(double frame_time);
    [[nodiscard]] JumpSnapshot interpolate_samples(const JumpSnapshot& a, const JumpSnapshot& b,
                                                    double alpha) const noexcept;
    void advance_tick_impl(const JumpInput& input, std::optional<WindSample> recorded);
    hill::HillProfile profile_;
    JumpConfig config_;
    WindField wind_field_;
    WindMeasurement measurement_;
    glm::dvec3 local_wind_{0};
    bool replaying_ = false;
    double inrun_s_ = 0.0;
    double inrun_speed_ = 0.0;
    std::optional<double> lip_speed_kmh_;
    std::uint64_t tick_ = 0;
    std::uint32_t state_ticks_ = 0;
    JumpState state_ = JumpState::OnGate;
    glm::dvec3 position_{0.0};
    glm::dvec3 velocity_{0.0};
    std::optional<double> takeoff_press_time_;
    std::optional<TakeoffResult> takeoff_result_;
    bool takeoff_held_ = false;
    TakeoffFoot takeoff_foot_ = TakeoffFoot::Both;
    double takeoff_bank_bias_ = 0.0;
    bool telemark_held_ = false;
    bool reverse_telemark_ = false;
    bool parallel_landing_ = false;
    std::optional<double> landing_press_time_;
    std::optional<LandingPrediction> prediction_;
    double impact_age_ = 0.;
    std::optional<LandingResult> landing_result_;
    std::optional<double> fall_line_x_;
    std::optional<hill::MeasurementRange> measurement_range_;
    FallLineStatus fall_line_status_ = FallLineStatus::Unverified;
    double ground_speed_ = 0.0;
    double brake_deceleration_ = 0.0;
    bool fall_settled_ = false;
    double fall_roll_ = 1.35;
    JumperPose pose_;
    FlightLoads flight_loads_{};
    double spread_input_ = 0.0;
    double pitch_ = 0.0;
    double balance_ = 0.0;
    double accumulator_ = 0.0;
    std::optional<JumpSnapshot> previous_;
    std::optional<JumpSnapshot> current_;
    std::vector<TickInput> input_log_;
    std::vector<JumpStateEvent> events_;

    void transition(JumpState next);
    void publish_snapshot();
    void update_pose(double dt);
    void advance_inrun();
    void apply_takeoff(double slope, double quality, std::optional<double> timing_error);
    void advance_flight(double dt);
    void touch_down(const SkiContact& hit, double time);
    void advance_ground(double dt);
    void advance_fall(double dt);
};

} // namespace ski::sim::physics
