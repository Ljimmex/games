#include "ski_sim/hill/hill_definition.hpp"
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>

using namespace ski::sim::hill;

namespace {

EnvironmentProfile valid_environment(const HillDefinition& hill) {
    EnvironmentProfile environment;
    environment.hillId = hill.id;
    environment.revision = "test.1";
    environment.units = "m";
    environment.treePrefab = "tree.pine.snow.v1";
    environment.towerPrefab = "tower.judge.wood.v1";
    environment.standPrefab = "stand.wood.six-row.v1";
    return environment;
}

struct ScratchFiles {
    std::vector<std::filesystem::path> paths;
    ~ScratchFiles() {
        std::error_code error;
        for (const auto& path : paths) std::filesystem::remove(path, error);
    }
    std::filesystem::path write(const std::string& name, const nlohmann::json& json) {
        auto path = std::filesystem::current_path() / name;
        std::ofstream output(path);
        output << json.dump(2);
        paths.push_back(path);
        return path;
    }
};

} // namespace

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
    SECTION("mismatched environment hill") {
        hill.environment = valid_environment(hill);
        hill.environment->hillId = "another-hill";
    }
    SECTION("unsupported environment version") {
        hill.environment = valid_environment(hill);
        hill.environment->version = 2;
    }
    SECTION("blank environment revision") {
        hill.environment = valid_environment(hill);
        hill.environment->revision = " ";
    }
    SECTION("unsupported environment units") {
        hill.environment = valid_environment(hill);
        hill.environment->units = "ft";
    }
    SECTION("unknown tree prefab") {
        hill.environment = valid_environment(hill);
        hill.environment->treePrefab = "tree.unknown";
    }
    SECTION("unknown tower prefab") {
        hill.environment = valid_environment(hill);
        hill.environment->towerPrefab = "tower.unknown";
    }
    SECTION("unknown stand prefab") {
        hill.environment = valid_environment(hill);
        hill.environment->standPrefab = "stand.unknown";
    }
    REQUIRE_THROWS_AS(validate(hill), std::invalid_argument);
}

TEST_CASE("Legacy K30 hill needs no environment field", "[hill-09]") {
    const auto hill = load_hill(SKI_TRAINING_HILL);
    REQUIRE_FALSE(hill.environment.has_value());
    REQUIRE(hill.start_gate().number == hill.gates.front().number);
    REQUIRE_NOTHROW(validate(hill));
    REQUIRE(hill.measuredMarkers.front().distanceMeters == hill.k);
    REQUIRE(hill.measuredMarkers.back().distanceMeters == hill.hs);
}

TEST_CASE("Fictional K60 uses the Zakopane-style scenery profile", "[hill-09]") {
    const auto hill = load_hill(SKI_TEST_HILL);
    REQUIRE(hill.environment.has_value());
    REQUIRE(hill.environment->hillId == hill.id);
    REQUIRE(hill.environment->inrunPrefab == "zakopane.gate-terrace");
    REQUIRE(hill.environment->winterScene.empty());
    REQUIRE(hill.environment->heightmap.empty());
    REQUIRE(hill.environment->seed == 2027);
}

TEST_CASE("Zakopane loads its external scenery profile", "[hill-09]") {
    const auto hill = load_hill(SKI_ZAKOPANE_HILL);
    REQUIRE(hill.environment.has_value());
    REQUIRE(hill.environment->hillId == hill.id);
    REQUIRE(hill.environment->version == 1);
    REQUIRE(hill.environment->revision == "winter-default.1");
    REQUIRE(hill.environment->units == "m");
    REQUIRE(hill.environment->seed == 2027);
    REQUIRE(hill.environment->treePrefab == "tree.pine.snow.v1");
    REQUIRE(hill.environment->towerPrefab == "tower.judge.wood.v1");
    REQUIRE(hill.environment->standPrefab == "stand.wood.six-row.v1");
    REQUIRE(hill.environment->inrunPrefab == "zakopane.gate-terrace");
    REQUIRE(hill.start_gate().number == 12);
    auto invalid = hill;
    invalid.defaultStartGate = 999;
    REQUIRE_THROWS_AS(validate(invalid), std::invalid_argument);
}

TEST_CASE("Hill loader rejects broken environment references and data", "[hill-09]") {
    std::ifstream source(SKI_TEST_HILL);
    auto hill = nlohmann::json::parse(source);
    auto environment = nlohmann::json{
        {"hillId", "test-hill"}, {"version", 1}, {"revision", "test.1"}, {"units", "m"}, {"seed", 2027},
        {"prefabs", {{"tree", "tree.pine.snow.v1"}, {"tower", "tower.judge.wood.v1"},
                     {"stand", "stand.wood.six-row.v1"}}}
    };
    ScratchFiles files;
    SECTION("missing profile") {
        hill["environmentProfile"] = "missing-environment.json";
    }
    SECTION("profile leaves package") {
        hill["environmentProfile"] = "../outside.json";
    }
    SECTION("profile has wrong hill id") {
        environment["hillId"] = "another-hill";
        files.write("hill09-wrong-id-environment.json", environment);
        hill["environmentProfile"] = "hill09-wrong-id-environment.json";
    }
    SECTION("profile has a negative seed") {
        environment["seed"] = -1;
        files.write("hill09-negative-seed-environment.json", environment);
        hill["environmentProfile"] = "hill09-negative-seed-environment.json";
    }
    SECTION("profile seed exceeds 32 bits") {
        environment["seed"] = 4294967296ULL;
        files.write("hill09-large-seed-environment.json", environment);
        hill["environmentProfile"] = "hill09-large-seed-environment.json";
    }
    SECTION("profile has unknown registry entry") {
        environment["prefabs"]["tree"] = "tree.unknown";
        files.write("hill09-unknown-prefab-environment.json", environment);
        hill["environmentProfile"] = "hill09-unknown-prefab-environment.json";
    }
    const auto path = files.write("hill09-invalid-hill.json", hill);
    REQUIRE_THROWS_AS(load_hill(path), std::invalid_argument);
}
