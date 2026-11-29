#pragma once

#include "ski_sim/hill/hill_definition.hpp"

namespace ski::sim::hill {

class HermiteSpline {
public:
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

    // s increases from zero at the top to the centreline arc length at takeoff.
    [[nodiscard]] double inrun_length() const { return arc_.back().s; }
    [[nodiscard]] double inrun_s_at_x(double x) const;
    [[nodiscard]] double inrun_x_at_s(double s) const;

private:
    struct Station { double x, s; };
    HermiteSpline inrun_, landing_, outrun_;
    std::vector<Station> arc_;
    void append_interval(const ProfilePoint& a, const ProfilePoint& b, unsigned depth);
};

} // namespace ski::sim::hill
