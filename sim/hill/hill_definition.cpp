#include "ski_sim/hill/hill_definition.hpp"

#include <nlohmann/json.hpp>
#include <cmath>
#include <fstream>
#include <limits>
#include <set>
#include <stdexcept>

namespace ski::sim::hill {
namespace {
using Json = nlohmann::json;

void require(bool condition, const std::string& message) {
    if (!condition) throw std::invalid_argument(message);
}

bool has_text(const std::string& text) {
    return text.find_first_not_of(" \t\n\r\f\v") != std::string::npos;
}

double number(const Json& object, const char* key) {
    const auto& value = object.at(key);
    require(value.is_number(), std::string(key) + " must be a number");
    return value.get<double>();
}

template<class T, class Parse>
std::vector<T> rows(const Json& root, const char* key, Parse parse) {
    const auto& array = root.at(key);
    require(array.is_array(), std::string(key) + " must be an array");
    std::vector<T> values;
    values.reserve(array.size());
    for (std::size_t i = 0; i < array.size(); ++i) {
        try {
            values.push_back(parse(array[i]));
        } catch (const std::exception& e) {
            throw std::invalid_argument(std::string(key) + "[" + std::to_string(i) + "]: " + e.what());
        }
    }
    return values;
}

ProfilePoint point(const Json& row) {
    return {number(row, "x"), number(row, "y"), number(row, "width"), number(row, "slope")};
}

HillDefinition decode(const Json& json) {
    HillDefinition hill;
    json.at("id").get_to(hill.id);
    json.at("homologationId").get_to(hill.homologationId);
    json.at("revision").get_to(hill.revision);
    json.at("license").get_to(hill.license);
    json.at("source").get_to(hill.source);
    if (json.contains("reference")) {
        const auto& data = json.at("reference");
        auto& reference = hill.reference.emplace();
        data.at("approximateGeometry").get_to(reference.approximateGeometry);
        if (!data.at("fallLineX").is_null())
            reference.fallLineX = number(data, "fallLineX");
        const auto& range = data.at("measurementRangeMeters");
        if (!range.is_null())
            reference.measurementRangeMeters = MeasurementRange{number(range, "minMeters"), number(range, "maxMeters")};
    }
    hill.k = number(json, "k");
    hill.hs = number(json, "hs");
    hill.basePoints = number(json, "basePoints");
    hill.pointsPerMeter = number(json, "pointsPerMeter");
    hill.gateFactor = number(json, "gateFactor");
    hill.headFactor = number(json, "headFactor");
    hill.tailFactor = number(json, "tailFactor");
    hill.inrun = rows<ProfilePoint>(json, "inrun", point);
    hill.landing = rows<ProfilePoint>(json, "landing", point);
    hill.outrun = rows<ProfilePoint>(json, "outrun", point);
    hill.gates = rows<Gate>(json, "gates", [](const Json& row) {
        const double n = number(row, "number");
        require(n >= 1 && n <= std::numeric_limits<int>::max() && std::trunc(n) == n,
                "number must be a positive integer in range");
        return Gate{static_cast<int>(n), number(row, "sInrunMeters")};
    });
    if (json.contains("defaultStartGate")) {
        const double n = number(json, "defaultStartGate");
        require(n >= 1 && n <= std::numeric_limits<int>::max() && std::trunc(n) == n,
                "defaultStartGate must be a positive gate number");
        hill.defaultStartGate = static_cast<int>(n);
    }
    hill.windZones = rows<WindZone>(json, "windZones", [](const Json& row) {
        return WindZone{number(row, "startX"), number(row, "endX"), number(row, "weight")};
    });
    hill.measuredMarkers = rows<DistanceMarker>(json, "measuredMarkers", [](const Json& row) {
        return DistanceMarker{number(row, "x"), number(row, "distanceMeters")};
    });
    return hill;
}

EnvironmentProfile decode_environment(const Json& data) {
    EnvironmentProfile environment;
    data.at("hillId").get_to(environment.hillId);
    data.at("revision").get_to(environment.revision);
    data.at("units").get_to(environment.units);
    const double version = number(data, "version");
    require(version == 1 && std::trunc(version) == version, "environment version must be integer 1");
    environment.version = static_cast<int>(version);
    const auto& seed = data.at("seed");
    require(seed.is_number_integer() || seed.is_number_unsigned(),
            "environment seed must be an unsigned 32-bit integer");
    std::uint64_t value = 0;
    if (seed.is_number_unsigned()) {
        value = seed.get<std::uint64_t>();
    } else {
        const auto signed_value = seed.get<std::int64_t>();
        require(signed_value >= 0, "environment seed must be nonnegative");
        value = static_cast<std::uint64_t>(signed_value);
    }
    require(value <= UINT32_MAX, "environment seed exceeds the unsigned 32-bit range");
    environment.seed = static_cast<std::uint32_t>(value);
    const auto local_asset = [&](const char* key) -> std::filesystem::path {
        if (!data.contains(key)) return {};
        const std::filesystem::path file(data.at(key).get<std::string>());
        require(!file.empty() && file == file.filename() && !file.has_root_path() &&
                file != "." && file != "..", std::string(key) + " must be a local filename");
        return file;
    };
    environment.heightmap = local_asset("heightmap");
    environment.winterScene = local_asset("winterScene");
    const auto& prefabs = data.at("prefabs");
    environment.inrunPrefab = prefabs.value("inrun", std::string{});
    prefabs.at("tree").get_to(environment.treePrefab);
    prefabs.at("tower").get_to(environment.towerPrefab);
    prefabs.at("stand").get_to(environment.standPrefab);
    return environment;
}

void validate_environment(const EnvironmentProfile& environment, const std::string& hill_id) {
    require(environment.hillId == hill_id, "environment hillId does not match the hill definition");
    require(environment.version == 1, "unsupported environment profile version");
    require(has_text(environment.revision), "environment revision must contain text");
    require(environment.units == "m", "environment units must be 'm'");
    const std::set<std::string> trees{"tree.pine.snow.v1"};
    const std::set<std::string> towers{"tower.judge.wood.v1"};
    const std::set<std::string> stands{"stand.wood.six-row.v1"};
    require(trees.contains(environment.treePrefab), "unknown tree prefab: " + environment.treePrefab);
    require(environment.inrunPrefab.empty() || environment.inrunPrefab == "zakopane.gate-terrace",
            "unknown inrun prefab: " + environment.inrunPrefab);
    require(towers.contains(environment.towerPrefab), "unknown tower prefab: " + environment.towerPrefab);
    require(stands.contains(environment.standPrefab), "unknown stand prefab: " + environment.standPrefab);
}

EnvironmentProfile load_environment(const std::filesystem::path& path, const std::string& hill_id) {
    std::ifstream input(path);
    require(input.good(), "Cannot open environment profile: " + path.string());
    try {
        auto environment = decode_environment(Json::parse(input));
        if (!environment.heightmap.empty()) environment.heightmap = path.parent_path() / environment.heightmap;
        if (!environment.winterScene.empty()) environment.winterScene = path.parent_path() / environment.winterScene;
        validate_environment(environment, hill_id);
        return environment;
    } catch (const Json::exception& e) {
        throw std::invalid_argument(path.string() + ": " + e.what());
    }
}

bool positive(double value) { return std::isfinite(value) && value > 0; }
bool close(double a, double b) { return std::abs(a - b) <= 1e-6; }

void profile(const std::vector<ProfilePoint>& points, const std::string& name) {
    require(points.size() >= 2, name + " needs at least two points");
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto& p = points[i];
        const auto where = name + "[" + std::to_string(i) + "]";
        require(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.slope),
                where + " must have finite coordinates and slope");
        require(positive(p.width), where + ".width must be positive");
        require(i == 0 || p.x > points[i - 1].x, where + ".x must increase");
    }
}
} // namespace

void validate(const HillDefinition& h) {
    const auto metadata = [](const std::string& text, const char* key) {
        require(has_text(text), std::string(key) + " must contain text");
    };
    metadata(h.id, "id");
    metadata(h.homologationId, "homologationId");
    metadata(h.revision, "revision");
    metadata(h.source, "source");
    metadata(h.license, "license");
    require(positive(h.k) && positive(h.hs) && h.hs >= h.k, "expected 0 < k <= hs");
    require(positive(h.basePoints), "basePoints must be positive");
    require(positive(h.pointsPerMeter), "pointsPerMeter must be positive");
    require(positive(h.gateFactor), "gateFactor must be positive");
    require(positive(h.headFactor), "headFactor must be positive");
    require(positive(h.tailFactor), "tailFactor must be positive");

    profile(h.inrun, "inrun");
    profile(h.landing, "landing");
    profile(h.outrun, "outrun");
    const auto& lip = h.inrun.back();
    require(close(lip.x, 0) && close(lip.y, 0), "inrun must end at the takeoff origin");
    require(h.landing.front().x >= 0, "landing must start at or beyond the takeoff x");
    const auto& end = h.landing.back();
    const auto& start = h.outrun.front();
    require(close(end.x, start.x) && close(end.y, start.y) && close(end.width, start.width),
            "landing and outrun must meet at the same point and width");
    require(close(end.slope, start.slope), "landing and outrun must share a tangent");

    if (h.reference) {
        if (const auto x = h.reference->fallLineX)
            require(*x >= start.x && *x <= h.outrun.back().x, "fallLineX must lie on the outrun");
        if (const auto range = h.reference->measurementRangeMeters)
            require(range->minMeters >= 0 && std::isfinite(range->maxMeters) && range->minMeters < range->maxMeters,
                    "measurementRangeMeters must be a finite increasing range of nonnegative distances");
    }
    if (h.environment) validate_environment(*h.environment, h.id);

    std::set<int> gate_numbers;
    for (const auto& gate : h.gates) {
        require(gate.number > 0 && gate_numbers.insert(gate.number).second,
                "gate numbers must be positive and unique");
        require(std::isfinite(gate.sInrunMeters) && gate.sInrunMeters >= 0,
                "gate sInrunMeters must be finite and nonnegative");
    }
    if (h.defaultStartGate)
        require(gate_numbers.contains(*h.defaultStartGate), "defaultStartGate is missing from gates");
    for (const auto& zone : h.windZones) {
        require(std::isfinite(zone.startX) && std::isfinite(zone.endX) && zone.startX < zone.endX,
                "wind zone must have an increasing, finite x interval");
        require(positive(zone.weight), "wind zone weight must be positive");
    }
    for (std::size_t i = 0; i < h.measuredMarkers.size(); ++i) {
        const auto& m = h.measuredMarkers[i];
        require(m.x >= h.landing.front().x && m.x <= h.outrun.back().x,
                "marker x must lie on landing or outrun");
        require(std::isfinite(m.distanceMeters) && m.distanceMeters >= 0,
                "marker distanceMeters must be finite and nonnegative");
        if (i > 0) {
            const auto& prev = h.measuredMarkers[i - 1];
            require(m.x > prev.x && m.distanceMeters > prev.distanceMeters,
                    "marker x and measured distance must both increase");
        }
    }
}

const Gate& HillDefinition::start_gate() const {
    if (!gates.empty() && !defaultStartGate) return gates.front();
    for (const auto& gate : gates)
        if (gate.number == defaultStartGate) return gate;
    throw std::invalid_argument("Hill has no matching start gate");
}

HillDefinition load_hill(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("Cannot open hill definition: " + path.string());
    try {
        const auto json = Json::parse(input);
        auto hill = decode(json);
        validate(hill);
        if (json.contains("environmentProfile")) {
            std::string reference;
            json.at("environmentProfile").get_to(reference);
            require(has_text(reference), "environmentProfile must contain a relative path");
            const std::filesystem::path relative(reference);
            require(!relative.is_absolute() && !relative.has_root_path(),
                    "environmentProfile must be a relative path");
            for (const auto& component : relative)
                require(component != "..", "environmentProfile cannot leave the hill package");
            hill.environment = load_environment(path.parent_path() / relative, hill.id);
        }
        validate(hill);
        return hill;
    } catch (const Json::exception& e) {
        throw std::invalid_argument(path.string() + ": " + e.what());
    } catch (const std::invalid_argument& e) {
        throw std::invalid_argument(path.string() + ": " + e.what());
    }
}
} // namespace ski::sim::hill
