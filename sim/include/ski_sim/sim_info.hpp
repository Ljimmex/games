#pragma once

#include <string_view>

namespace ski::sim {

/// Returns the semantic version of the headless simulation library.
[[nodiscard]] std::string_view version() noexcept;

/// Returns the fixed simulation timestep in seconds (120 Hz).
[[nodiscard]] constexpr double fixed_timestep_seconds() noexcept {
    return 1.0 / 120.0;
}

} // namespace ski::sim
