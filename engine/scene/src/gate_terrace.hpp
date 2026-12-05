#pragma once

#include "ski_sim/hill/mesh_data.hpp"

namespace ski::scene {
void add_gate_terrace(sim::hill::MeshData& mesh, const sim::hill::HillProfile& profile,
                      const sim::hill::HillDefinition& definition);
}
