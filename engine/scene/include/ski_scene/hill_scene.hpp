#pragma once

#include "ski_render/scene_data.hpp"

namespace ski::scene {
render::SceneData build_hill_scene(const sim::hill::HillDefinition& def,
                                   const sim::hill::HillProfile& profile, std::uint32_t seed);
}
