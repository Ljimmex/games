#include "ski_sim/physics/wind.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace ski::sim::physics {
namespace {
double smooth(double t) { return t*t*(3. - 2.*t); }

// Value noise on a space/time lattice. Hashing coordinates makes sampling
// independent of evaluation order, render rate and the number of sensors.
double noise(std::uint32_t seed, double space, double time) {
    if (!std::isfinite(space) || !std::isfinite(time))
        throw std::invalid_argument("Invalid wind sample coordinates");
    const auto value = [seed](double x, double t) {
        const auto index = [](double i) {
            return static_cast<std::uint32_t>(static_cast<std::int64_t>(std::fmod(i, 4294967296.)));
        };
        auto h = seed ^ (index(x)*0x9e3779b9u) ^ (index(t)*0x85ebca6bu);
        h = (h ^ (h >> 16)) * 0x7feb352du;
        h = (h ^ (h >> 15)) * 0x846ca68bu;
        return (h ^ (h >> 16)) / 2147483647.5 - 1.;
    };
    const double x = std::floor(space), t = std::floor(time);
    const auto row = [&](double y) {
        return std::lerp(value(x,y), value(x+1.,y), smooth(space-x));
    };
    return std::lerp(row(t), row(t+1.), smooth(time-t));
}
}

WindField::WindField(glm::dvec3 base, Weather weather) : base_(base), weather_(std::move(weather)) {
    const auto valid = [](double v) { return v >= 0. && v <= 80.; };
    if (!std::isfinite(base.x) || !std::isfinite(base.y) || !std::isfinite(base.z) ||
        !valid(weather_.gustMps) || !valid(weather_.turbulenceMps))
        throw std::invalid_argument("Invalid wind or weather amplitude");
    for (const auto& zone : weather_.shelters)
        if (!(zone.startX < zone.endX && std::isfinite(zone.endX-zone.startX) &&
              zone.reduction >= 0. && zone.reduction <= 1.))
            throw std::invalid_argument("Invalid wind shelter");
}

glm::dvec3 WindField::sample(glm::dvec3 p, double seconds) const {
    auto wind = base_;
    if (weather_.gustMps || weather_.turbulenceMps) {
        for (int i=0; i<3; ++i) {
            const auto key = weather_.seed + 0x9e3779b9u * (i+1u);
            const double x = p.x + (.35 + .2*i)*p.y + (i-1.)*p.z;
            const double gust = noise(key, x/40., seconds/1.6);
            const double eddy = noise(key ^ 0xa53ce09bu, (x + .4*p.z)/6., seconds/.24);
            const double scale = i == 0 ? 1. : i == 1 ? .20 : .65;
            wind[i] += scale * (weather_.gustMps * gust + weather_.turbulenceMps * eddy);
        }
    }
    for (const auto& z : weather_.shelters) {
        if (p.x <= z.startX || p.x >= z.endX) continue;
        const double u = (p.x-z.startX)/(z.endX-z.startX);
        wind *= 1. - z.reduction*smooth(std::min(1., 4.*std::min(u,1.-u)));
    }
    return wind;
}

WindMeasurement::WindMeasurement(const hill::HillDefinition& hill, const hill::HillProfile& profile)
    : head_(hill.headFactor), tail_(hill.tailFactor) {
    const auto sensor = [&](double x, double weight) {
        x = std::clamp(x, profile.landing().min_x(), profile.outrun().max_x());
        sensors_.push_back({{x, profile.sample_height(x) + 2., 0.}, weight});
    };
    for (const auto& zone : hill.windZones)
        sensor(std::midpoint(zone.startX,zone.endX), zone.weight);
    if (sensors_.empty()) {
        const auto& slope = profile.landing();
        for (double u : {.2,.5,.8}) sensor(std::lerp(slope.min_x(),slope.max_x(),u), 1.);
    }
}

double WindMeasurement::read(const WindField& field, double seconds) const {
    double result = 0., total = 0.;
    for (const auto& sensor : sensors_) {
        total += sensor.weight;
        result = std::lerp(result, -field.sample(sensor.position,seconds).x, sensor.weight/total);
    }
    return result;
}

void WindMeasurement::accumulate(double headwind, double dt) {
    if (dt <= 0.) return;
    duration_ += dt;
    mean_ = std::lerp(mean_, headwind, dt/duration_);
}

double WindMeasurement::compensation_points() const noexcept {
    return -mean_ * (mean_ >= 0. ? head_ : tail_);
}
} // namespace ski::sim::physics
