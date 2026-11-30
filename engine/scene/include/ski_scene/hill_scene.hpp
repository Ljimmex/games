#pragma once

#include "ski_render/scene_data.hpp"
#include "ski_scene/hill_lines.hpp"

namespace ski::scene {
[[nodiscard]] inline std::uint32_t hill_scene_seed(const sim::hill::HillDefinition& definition,
                                                   std::uint32_t fallback) noexcept {
    return definition.environment ? definition.environment->seed : fallback;
}
render::SceneData build_hill_scene(const sim::hill::HillDefinition& def,
                                   const sim::hill::HillProfile& profile, std::uint32_t seed);
render::SceneData build_hill_scene(const sim::hill::HillDefinition& def,
                                   const sim::hill::HillProfile& profile,
                                   const HillLineManager& lines, std::uint32_t seed);
}
