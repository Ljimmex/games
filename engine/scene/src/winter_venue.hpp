#pragma once
#include "ski_sim/hill/mesh_data.hpp"
#include <filesystem>

namespace ski::scene {
void add_winter_venue(sim::hill::MeshData& mesh, const std::filesystem::path& path);
}
