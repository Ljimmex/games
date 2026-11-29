#pragma once

#include <string_view>

namespace ski::engine {

/// Returns the engine module identifier string.
[[nodiscard]] std::string_view engine_banner() noexcept;

} // namespace ski::engine
