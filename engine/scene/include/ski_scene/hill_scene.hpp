#pragma once

#include "ski_render/scene_data.hpp"
#include "ski_scene/hill_lines.hpp"

namespace ski::scene {
render::SceneData build_hill_scene(const sim::hill::HillDefinition& def,
                                   const sim::hill::HillProfile& profile, std::uint32_t seed);
render::SceneData build_hill_scene(const sim::hill::HillDefinition& def,
                                   const sim::hill::HillProfile& profile,
                                   const HillLineManager& lines, std::uint32_t seed);
}
