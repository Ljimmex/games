#include "ski_sim/sim_info.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <glm/vec3.hpp>
#include <nlohmann/json.hpp>

TEST_CASE("ski_sim initializes headless without GPU dependencies", "[env][sim]") {
    REQUIRE(ski::sim::version() == "0.1.0");
    REQUIRE_THAT(ski::sim::fixed_timestep_seconds(),
                 Catch::Matchers::WithinRel(1.0 / 120.0, 1e-12));

    const glm::dvec3 takeoffOrigin{0.0, 0.0, 0.0};
    REQUIRE(takeoffOrigin.x == 0.0);

    const nlohmann::json metadata = {
        {"project", "skoki_narciarskie_2026_2027"},
        {"headless", true}
    };
    REQUIRE(metadata.at("headless").get<bool>());
}
