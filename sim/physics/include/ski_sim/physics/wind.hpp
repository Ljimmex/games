#pragma once

#include "ski_sim/hill/hill_profile.hpp"
#include <glm/vec3.hpp>
#include <cstdint>
#include <vector>

namespace ski::sim::physics {

struct Shelter {
    double startX{}, endX{}, reduction{}; // smooth attenuation, 0..1
};

struct Weather {
    std::uint32_t seed = 2027;
    double gustMps{}, turbulenceMps{};
    std::vector<Shelter> shelters;
};

struct WindSample {
    glm::dvec3 local{0}; // air velocity in hill axes
    double measuredHeadwind{}; // positive into the jumper
};

class WindField {
public:
    WindField(glm::dvec3 base, Weather weather);
    [[nodiscard]] glm::dvec3 sample(glm::dvec3 position, double seconds) const;
private:
    glm::dvec3 base_;
    Weather weather_;
};

// Fixed sensors for provisional scoring. No feedback into the flight forces.
class WindMeasurement {
public:
    WindMeasurement(const hill::HillDefinition& hill, const hill::HillProfile& profile);
    [[nodiscard]] double read(const WindField& field, double seconds) const;
    void accumulate(double headwind, double dt);
    [[nodiscard]] double mean_headwind() const noexcept { return mean_; }
    [[nodiscard]] double compensation_points() const noexcept;
private:
    struct Sensor { glm::dvec3 position; double weight; };
    std::vector<Sensor> sensors_;
    double head_, tail_, duration_{}, mean_{};
};

} // namespace ski::sim::physics
