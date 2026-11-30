#pragma once
#include "ski_sim/hill/mesh_data.hpp"

namespace ski::scene {
sim::hill::MeshData build_hill_scene(const sim::hill::HillDefinition& def,
                                     const sim::hill::HillProfile& profile, std::uint32_t seed);
}
