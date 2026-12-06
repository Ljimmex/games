#pragma once

#include "ski_sim/hill/hill_definition.hpp"
#include <algorithm>
#include <cstddef>
#include <ranges>

namespace ski::app {

inline const sim::hill::Gate* gate_at_offset(const sim::hill::HillDefinition& hill,
                                             int current, int direction) {
    if (hill.gates.empty() || (direction != -1 && direction != 1)) return nullptr;
    const auto it = std::ranges::find_if(hill.gates, [current](const auto& gate) {
        return gate.number == current;
    });
    if (it == hill.gates.end()) return nullptr;
    const auto index = static_cast<std::ptrdiff_t>(it - hill.gates.begin());
    const auto last = static_cast<std::ptrdiff_t>(hill.gates.size() - 1);
    return &hill.gates[std::clamp(index + direction, std::ptrdiff_t{0}, last)];
}

} // namespace ski::app
