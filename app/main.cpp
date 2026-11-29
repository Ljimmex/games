#include "ski_engine/engine_stub.hpp"
#include "ski_sim/sim_info.hpp"

#include <iostream>

int main() {
    std::cout << ski::engine::engine_banner()
              << " | sim v" << ski::sim::version() << '\n';
    return 0;
}
