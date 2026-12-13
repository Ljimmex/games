#include "ski_sim/hill/hill_profile.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <ranges>
#include <stdexcept>

namespace ski::sim::hill {
namespace {
// Clip [lo, hi] to the region where a line with endpoint values a,b is >= 0.
bool clip(double a, double b, double& lo, double& hi) {
    if (a < 0 && b < 0)
        return false;
    if (a < 0)
        lo = std::max(lo, a / (a - b));
    if (b < 0)
        hi = std::min(hi, a / (a - b));
    return lo <= hi;
}

glm::dvec3 normal_from_slope(double slope) {
    const double length = std::hypot(1., slope);
    return {-slope / length, 1. / length, 0};
}

// On a single Hermite span the vertical gap is a cubic. Its derivative
// partitions it into monotone intervals, including touches without a sign change.
struct SpanGap {
    double t0, t1;
    double g0, g1, d0, d1;

    double cubic() const { return d0 + d1 - 2 * (g1 - g0); }
    double quadratic() const { return 3 * (g1 - g0) - 2 * d0 - d1; }
    double at(double u) const {
        return u == 1 ? g1 : ((cubic() * u + quadratic()) * u + d0) * u + g0;
    }
    std::array<double, 3> stops() const;
};

std::array<double, 3> SpanGap::stops() const {
    const double a = cubic(), b = quadratic();
    std::array<double, 3> stops{1, 1, 1};
    std::size_t count = 0;
    auto add = [&](double u) {
        if (u > 0 && u < 1)
            stops[count++] = u;
    };
    if (a == 0) {
        if (b != 0)
            add(-d0 / (2 * b));
    } else {
        const double disc = std::fma(-3 * a, d0, b * b);
        if (disc >= 0) {
            const double q = -b - std::copysign(std::sqrt(disc), b);
            add(q / (3 * a));
            if (q != 0)
                add(d0 / q);
        }
    }
    std::sort(stops.begin(), stops.end());
    return stops;
}

std::optional<double> first_contact(const SpanGap& gap) {
    constexpr double tolerance = 1e-9; // vertical metres
    if (gap.g0 <= tolerance) return 0.;
    double lo = 0;
    for (double hi : gap.stops()) {
        const double end_gap = gap.at(hi);
        if (end_gap <= tolerance) {
            if (end_gap >= 0)
                return hi;
            for (int i = 0; i < 54; ++i) {
                const double mid = std::midpoint(lo, hi);
                if (gap.at(mid) > 0)
                    lo = mid;
                else
                    hi = mid;
            }
            return hi;
        }
        lo = hi;
        if (hi == 1)
            break;
    }
    return std::nullopt;
}

std::optional<SpanGap> span_gap(const HermiteSpline& spline, const ProfilePoint& left,
                                const ProfilePoint& right, glm::dvec3 from, glm::dvec3 to) {
    double begin = 0, end = 1;
    if (!clip(from.x - left.x, to.x - left.x, begin, end) ||
        !clip(right.x - from.x, right.x - to.x, begin, end))
        return std::nullopt;
    const auto x_at = [&](double t) { return std::clamp(std::lerp(from.x, to.x, t), left.x, right.x); };
    const auto z_at = [&](double t) { return std::lerp(from.z, to.z, t); };
    const double w0 = spline.sample(x_at(begin)).width * 0.5;
    const double w1 = spline.sample(x_at(end)).width * 0.5;
    double lo = 0, hi = 1;
    if (!clip(w0 - z_at(begin), w1 - z_at(end), lo, hi) || !clip(w0 + z_at(begin), w1 + z_at(end), lo, hi))
        return std::nullopt;
    const double t0 = std::lerp(begin, end, lo), t1 = std::lerp(begin, end, hi);
    const auto p0 = spline.sample(x_at(t0)), p1 = spline.sample(x_at(t1));
    const double y0 = std::lerp(from.y, to.y, t0), y1 = std::lerp(from.y, to.y, t1);
    const double dx = p1.x - p0.x, dy = y1 - y0;
    return SpanGap{t0, t1, y0 - p0.y, y1 - p1.y, dy - dx * p0.slope, dy - dx * p1.slope};
}

template<class Visit>
void visit_gaps(const HermiteSpline& spline, glm::dvec3 from, glm::dvec3 to, Visit visit) {
    for (int axis = 0; axis < 3; ++axis)
        if (!std::isfinite(from[axis]) || !std::isfinite(to[axis]))
            throw std::invalid_argument("Non-finite hill sweep");
    const auto& points = spline.knots();
    auto right = std::ranges::lower_bound(points, std::min(from.x, to.x), {}, &ProfilePoint::x);
    if (right == points.begin()) ++right;
    for (; right != points.end() && (right - 1)->x <= std::max(from.x, to.x); ++right) {
        if (const auto gap = span_gap(spline, *(right - 1), *right, from, to))
            visit(*gap);
    }
}
} // namespace

const HermiteSpline& HillProfile::ground(double x) const {
    return x <= landing_.max_x() ? landing_ : outrun_;
}

double HillProfile::sample_height(double x) const { return ground(x).sample(x).y; }

glm::dvec3 HillProfile::sample_normal(double x) const { return normal_from_slope(ground(x).sample(x).slope); }

std::optional<HillContact> HermiteSpline::sweep_contact(glm::dvec3 from, glm::dvec3 to) const {
    std::optional<HillContact> earliest;
    visit_gaps(*this, from, to, [&](const SpanGap& gap) {
        const auto u = first_contact(gap);
        if (!u) return;
        const double t = std::lerp(gap.t0, gap.t1, *u);
        if (earliest && earliest->fraction <= t) return;
        const auto p = sample(std::clamp(std::lerp(from.x, to.x, t), min_x(), max_x()));
        earliest = HillContact{t, {p.x, p.y, std::lerp(from.z, to.z, t)}, normal_from_slope(p.slope)};
    });
    return earliest;
}

double HermiteSpline::support_lift(glm::dvec3 from, glm::dvec3 to) const {
    double lift = 0;
    visit_gaps(*this, from, to, [&](const SpanGap& gap) {
        lift = std::max(lift, -gap.g0);
        for (double u : gap.stops()) {
            lift = std::max(lift, -gap.at(u));
            if (u == 1) break;
        }
    });
    return lift;
}

std::optional<HillContact> HillProfile::sweep_contact(glm::dvec3 from, glm::dvec3 to) const {
    const auto landing = landing_.sweep_contact(from, to);
    const auto outrun = outrun_.sweep_contact(from, to);
    if (outrun && (!landing || outrun->fraction < landing->fraction)) return outrun;
    return landing;
}

double HillProfile::distance_at_contact(double x) const {
    if (!(x >= landing_.min_x() && x <= outrun_.max_x()))
        throw std::out_of_range("Distance query outside landing and outrun");
    auto next = std::ranges::lower_bound(markers_, x, {}, &DistanceMarker::x);
    if (next != markers_.end() && next->x == x)
        return next->distanceMeters;
    if (markers_.size() < 2)
        throw std::domain_error("Insufficient hill distance calibration");
    if (next == markers_.begin())
        ++next;
    if (next == markers_.end())
        --next;
    const auto& prev = *(next - 1);
    return std::max(0.,
                    std::lerp(prev.distanceMeters, next->distanceMeters, (x - prev.x) / (next->x - prev.x)));
}

DistanceCrossSection HillProfile::cross_section_at_distance(double distance_meters) const {
    if (!std::isfinite(distance_meters))
        throw std::invalid_argument("Distance target must be finite");
    if (!has_distance_calibration()) return {};

    const double start = landing_.min_x();
    const double end = outrun_.max_x();
    const double low = distance_at_contact(start);
    const double high = distance_at_contact(end);
    DistanceCrossSection result;
    if (distance_meters < low) {
        result.status = DistanceQueryStatus::BeforeLanding;
        return result;
    }
    if (distance_meters > high) {
        result.status = DistanceQueryStatus::AfterOutrun;
        return result;
    }

    if (distance_meters == low)
        result.x = start;
    else if (distance_meters == high)
        result.x = end;
    else {
        auto next = std::ranges::lower_bound(markers_, distance_meters, {}, &DistanceMarker::distanceMeters);
        if (next != markers_.end() && next->distanceMeters == distance_meters) {
            result.x = next->x;
        } else {
            if (next == markers_.begin()) ++next;
            if (next == markers_.end()) --next;
            const auto& prev = *(next - 1);
            const double fraction = (distance_meters - prev.distanceMeters) /
                                    (next->distanceMeters - prev.distanceMeters);
            result.x = std::lerp(prev.x, next->x, fraction);
        }
    }
    const auto cross_section = ground(result.x).sample(result.x);
    result.y = cross_section.y;
    result.width = cross_section.width;
    result.normal = normal_from_slope(cross_section.slope);
    result.status = DistanceQueryStatus::Ok;
    return result;
}
} // namespace ski::sim::hill
