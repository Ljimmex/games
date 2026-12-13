#pragma once

#include "ski_sim/physics/jump_sim.hpp"
#include <nlohmann/json_fwd.hpp>

namespace ski::sim::physics {
nlohmann::json physics_profile(const JumpConfig& c);
void read_physics_profile(const nlohmann::json& data, JumpConfig& c);
}
