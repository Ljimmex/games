#pragma once
#include "ski_scene/hill_scene.hpp"

namespace ski::scene {
double inrun_ground_height(const sim::hill::ProfilePoint& station, double lip_ground);
void add_landscape(render::SceneData& scene, const sim::hill::HillProfile& profile,
                   const std::filesystem::path& dem, std::uint32_t seed, bool gate_terrace);
sim::hill::MeshData make_spruce(bool distant);
} // namespace ski::scene
