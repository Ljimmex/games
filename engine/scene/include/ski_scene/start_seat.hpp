#pragma once
#include "ski_sim/hill/hill_profile.hpp"
#include <algorithm>

namespace ski::scene {
struct StartSeat {
    sim::hill::ProfilePoint station;
    float deck_height;
    static constexpr float thickness = .085f;
    glm::vec3 contact() const { return {station.x, station.y + deck_height + thickness, 0.}; }
};
inline StartSeat start_seat(const sim::hill::HillProfile& p, const sim::hill::Gate& gate) {
    const auto& in = p.inrun();
    const double x = p.inrun_x_at_s(gate.sInrunMeters);
    const auto station = in.sample(std::max(in.min_x(), x - .31));
    // Seat height is measured above the skis, not above the higher snow behind them.
    const float top = float(in.sample(x).y + .455);
    return {station, top - float(station.y) - StartSeat::thickness};
}
} // namespace ski::scene
