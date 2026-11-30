#include "ski_sim/hill/hill_definition.hpp"
#include <catch2/catch_test_macros.hpp>
#include <limits>
#include <stdexcept>

using namespace ski::sim::hill;

TEST_CASE("Fictional hill loads with separate takeoff and calibrated markers", "[hill]") {
    const auto hill = load_hill(SKI_TEST_HILL);
    REQUIRE(hill.id == "test-hill");
    REQUIRE(hill.landing.front().y < hill.inrun.back().y);
    REQUIRE(hill.gates.at(1).sInrunMeters == 5);
    REQUIRE(hill.windZones.at(1).startX == 32);
    REQUIRE(hill.measuredMarkers.at(0).distanceMeters == hill.k);
    REQUIRE(hill.measuredMarkers.at(1).distanceMeters == hill.hs);
    REQUIRE(hill.measuredMarkers.at(0).x != hill.k);
}

TEST_CASE("Hill validator rejects invalid geometry and metadata", "[hill]") {
    auto hill = load_hill(SKI_TEST_HILL);
    SECTION("missing segment") { hill.inrun.clear(); }
    SECTION("duplicate station") { hill.landing[1].x = hill.landing[0].x; }
    SECTION("reversed station") { hill.outrun.back().x = 0; }
    SECTION("displaced takeoff") { hill.inrun.back().y = 1; }
    SECTION("horizontal gap") { hill.outrun.front().x += 0.1; }
    SECTION("vertical gap") { hill.outrun.front().y += 0.1; }
    SECTION("width discontinuity") { hill.outrun.front().width += 0.1; }
    SECTION("tangent discontinuity") { hill.outrun.front().slope += 0.1; }
    SECTION("zero width") { hill.landing.front().width = 0; }
    SECTION("blank source") { hill.source = " \t"; }
    SECTION("missing license") { hill.license.clear(); }
    SECTION("HS below K") { hill.hs = hill.k - 1; }
    SECTION("fall line beyond the outrun") { hill.reference.emplace().fallLineX = hill.outrun.back().x + 1; }
    SECTION("reversed official range") { hill.reference.emplace().measurementRangeMeters = MeasurementRange{140, 109}; }
    SECTION("negative official range") { hill.reference.emplace().measurementRangeMeters = MeasurementRange{-1, 140}; }
    SECTION("negative gate factor") { hill.gateFactor = -1; }
    SECTION("zero points per metre") { hill.pointsPerMeter = 0; }
    SECTION("infinite compensation") { hill.tailFactor = std::numeric_limits<double>::infinity(); }
    SECTION("duplicate gate") { hill.gates.push_back(hill.gates.front()); }
    SECTION("reversed wind zone") { hill.windZones[0].endX = -5; }
    SECTION("reversed measured distances") { hill.measuredMarkers[1].distanceMeters = 1; }
    REQUIRE_THROWS_AS(validate(hill), std::invalid_argument);
}
