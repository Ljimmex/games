#include "ski_sim/hill/hill_profile.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numeric>
#include <ranges>
#include <stdexcept>

namespace ski::sim::hill {
namespace {

template<class Rows, class Field>
auto upper_station(const Rows& rows, double value, Field field) {
    if (!std::isfinite(value) || value < rows.front().*field || value > rows.back().*field)
        throw std::out_of_range("Hill profile query outside its finite domain");
    return std::ranges::upper_bound(rows, value, {}, field);
}

ProfilePoint interpolate(const ProfilePoint& a, const ProfilePoint& b, double x) {
    const double dx = b.x - a.x;
    const double t = (x - a.x) / dx;
    const double secant = (b.y - a.y) / dx;
    // Hermite height as a linear interpolant plus the endpoint slope corrections.
    const double left = a.slope - secant;
    const double right = secant - b.slope;
    const double correction = std::lerp(left, right, t);
    const double y = std::lerp(a.y, b.y, t) + dx * (t * (1 - t)) * correction;
    const double slope = secant + (1 - 2*t) * correction + t * (1 - t) * (right - left);
    if (!std::isfinite(y) || !std::isfinite(slope))
        throw std::invalid_argument("Unrepresentable Hermite profile");
    return {x, y, std::lerp(a.width, b.width, t), slope};
}

const HillDefinition& validated(const HillDefinition& definition) {
    validate(definition);
    return definition;
}
} // namespace

HermiteSpline::HermiteSpline(const std::vector<ProfilePoint>& points) : points_(points) {
    for (std::size_t i = 1; i < points.size(); ++i) {
        const auto& a = points[i - 1];
        const auto& b = points[i];
        interpolate(a, b, std::midpoint(a.x, b.x));
    }
}

ProfilePoint HermiteSpline::sample(double x) const {
    const auto next = upper_station(points_, x, &ProfilePoint::x);
    const auto& a = *std::prev(next);
    if (x == a.x) return a;
    return interpolate(a, *next, x);
}

double HermiteSpline::angle_radians(double x) const {
    return std::atan(sample(x).slope);
}

HillProfile::HillProfile(const HillDefinition& definition)
    : inrun_(validated(definition).inrun), landing_(definition.landing), outrun_(definition.outrun),
      arc_{{inrun_.min_x(), 0}}, markers_(definition.measuredMarkers) {
    // The definition accepts a micrometre of seam tolerance. Use the same
    // boundary for analytical queries as for the rendered landing mesh.
    if (outrun_.points_[1].x <= landing_.max_x())
        throw std::invalid_argument("Outrun ends its first span before the landing seam");
    outrun_.points_.front() = landing_.points_.back();
    if (!markers_.empty() && markers_.front().x > 0 && markers_.front().distanceMeters > 0)
        markers_.insert(markers_.begin(), {0, 0});
    for (std::size_t i = 1; i < definition.inrun.size(); ++i)
        append_interval(definition.inrun[i - 1], definition.inrun[i], 0);
    for (const auto& gate : definition.gates)
        if (gate.sInrunMeters > inrun_length())
            throw std::invalid_argument("Gate lies beyond the end of the inrun");
}

void HillProfile::append_interval(const ProfilePoint& a, const ProfilePoint& b, unsigned depth) {
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double chord = std::hypot(dx, dy);
    // Hermite-to-Bezier conversion: the control polygon bounds the arc from above.
    const double third = dx / 3;
    const double first = third * a.slope;
    const double last = third * b.slope;
    const double polygon = std::hypot(third, first) + std::hypot(third, dy - first - last)
                         + std::hypot(third, last);
    // s'(x) = hypot(1, y'). Its variation is bounded by the range of the
    // quadratic Bezier derivative controls. This also resolves speed changes
    // on nearly straight sections when interpolating x <-> s between rows.
    const double middle = 3 * (dy / dx) - a.slope - b.slope;
    const auto [low, high] = std::minmax({a.slope, middle, b.slope});
    if (std::isfinite(polygon) && polygon - chord <= 1e-7 * dx && (high - low) * dx <= 1e-4) {
        const double s = arc_.back().s + std::midpoint(chord, polygon);
        if (!std::isfinite(s) || s <= arc_.back().s)
            throw std::invalid_argument("Unrepresentable inrun arc length");
        arc_.push_back({b.x, s});
        return;
    }
    const double x = std::midpoint(a.x, b.x);
    if (depth == 24 || x <= a.x || x >= b.x || arc_.size() >= 1'000'000)
        throw std::invalid_argument("Cannot resolve inrun arc length to the required precision");
    const auto mid = interpolate(a, b, x);
    append_interval(a, mid, depth + 1);
    append_interval(mid, b, depth + 1);
}

double HillProfile::inrun_s_at_x(double x) const {
    const auto next = upper_station(arc_, x, &Station::x);
    const auto& a = *std::prev(next);
    if (x == a.x) return a.s;
    return std::lerp(a.s, next->s, (x - a.x) / (next->x - a.x));
}

double HillProfile::inrun_x_at_s(double s) const {
    const auto next = upper_station(arc_, s, &Station::s);
    const auto& a = *std::prev(next);
    if (s == a.s) return a.x;
    return std::lerp(a.x, next->x, (s - a.s) / (next->s - a.s));
}

} // namespace ski::sim::hill
