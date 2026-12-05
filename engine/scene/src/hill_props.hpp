#pragma once

#include "ski_render/scene_data.hpp"
#include "ski_sim/hill/hill_profile.hpp"

#include <cstdint>

namespace ski::scene {

// DSJ4-style stadium furniture for reference hills: judge tower, a covered
// grandstand with a seated crowd, floodlight masts, wind flags, a back fence
// and the hill name painted on the landing.
void add_stadium_props(render::SceneData& scene, const sim::hill::HillProfile& profile,
                       std::uint32_t seed);

} // namespace ski::scene
