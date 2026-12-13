#pragma once

#include "ski_sim/hill/hill_definition.hpp"

#include <glm/vec3.hpp>
#include <optional>

namespace ski::sim::hill {

struct HillContact {
    double fraction; // fraction of the movement step in [0, 1]
    glm::dvec3 position, normal;
};

enum class DistanceQueryStatus {
    Ok,
    Uncalibrated,
    BeforeLanding,
    AfterOutrun,
};

struct DistanceCrossSection {
    double x = 0;
    double y = 0;
    double width = 0;
    glm::dvec3 normal{0, 1, 0};
    DistanceQueryStatus status = DistanceQueryStatus::Uncalibrated;
};

class HermiteSpline {
public:
    [[nodiscard]] std::optional<HillContact> sweep_contact(glm::dvec3 from, glm::dvec3 to) const;
    // Minimum vertical translation that clears the whole segment, in metres.
    [[nodiscard]] double support_lift(glm::dvec3 from, glm::dvec3 to) const;
    // x is in metres. Queries outside the closed domain throw std::out_of_range.
    [[nodiscard]] ProfilePoint sample(double x) const;
    [[nodiscard]] double angle_radians(double x) const;
    [[nodiscard]] const std::vector<ProfilePoint>& knots() const { return points_; }
    [[nodiscard]] double min_x() const { return points_.front().x; }
    [[nodiscard]] double max_x() const { return points_.back().x; }

private:
    friend class HillProfile;
    explicit HermiteSpline(const std::vector<ProfilePoint>& points);
    std::vector<ProfilePoint> points_;
};

class HillProfile {
public:
    explicit HillProfile(const HillDefinition& definition);

    [[nodiscard]] const HermiteSpline& inrun() const { return inrun_; }
    [[nodiscard]] const HermiteSpline& landing() const { return landing_; }
    [[nodiscard]] const HermiteSpline& outrun() const { return outrun_; }

    // The landing surface continues onto the outrun, including directly below the lip.
    [[nodiscard]] double sample_height(double x) const;
    [[nodiscard]] glm::dvec3 sample_normal(double x) const;
    // Earliest contact with terrain inside its authored width. Initial overlap
    // returns fraction zero and the corresponding point on the surface.
    [[nodiscard]] std::optional<HillContact> sweep_contact(glm::dvec3 from, glm::dvec3 to) const;
    // Unrounded metres. Piecewise linear between markers, with a zero anchor
    // at x=0 when compatible. Extend the nearest calibrated slope at the ends.
    [[nodiscard]] double distance_at_contact(double x) const;
    [[nodiscard]] bool has_distance_calibration() const { return markers_.size() >= 2; }
    // Inverse of distance_at_contact. Finite targets outside the authored
    // landing/outrun return a status instead of throwing or clamping.
    [[nodiscard]] DistanceCrossSection cross_section_at_distance(double distance_meters) const;

    // s increases from zero at the top to the centreline arc length at takeoff.
    [[nodiscard]] double inrun_length() const { return arc_.back().s; }
    [[nodiscard]] double inrun_s_at_x(double x) const;
    [[nodiscard]] double inrun_x_at_s(double s) const;

private:
    struct Station { double x, s; };
    HermiteSpline inrun_, landing_, outrun_;
    std::vector<Station> arc_;
    std::vector<DistanceMarker> markers_;
    [[nodiscard]] const HermiteSpline& ground(double x) const;
    void append_interval(const ProfilePoint& a, const ProfilePoint& b, unsigned depth);
};

} // namespace ski::sim::hill
