#pragma once
#include "ski_scene/hill_scene.hpp"

namespace ski::scene {
void add_landscape(render::SceneData& scene, const sim::hill::HillProfile& profile,
                   const std::filesystem::path& dem, std::uint32_t seed);
sim::hill::MeshData make_spruce(bool distant);
} // namespace ski::scene
