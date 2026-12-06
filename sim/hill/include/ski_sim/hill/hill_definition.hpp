#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace ski::sim::hill {

// Right-handed coordinates in metres: +x down the hill, +y up, +z across.
// Width spans the entire hill. Slope is dy/dx.
struct ProfilePoint { double x{}, y{}, width{}, slope{}; };
struct Gate { int number{}; double sInrunMeters{}; }; // arc length from the top of the inrun
struct WindZone { double startX{}, endX{}, weight{}; };
struct DistanceMarker { double x{}, distanceMeters{}; };

struct MeasurementRange { double minMeters{}, maxMeters{}; };
struct HillReference {
    bool approximateGeometry{};
    std::optional<double> fallLineX; // Verified local outrun coordinate, when published.
    std::optional<MeasurementRange> measurementRangeMeters; // Official sport distances.
};

struct EnvironmentProfile {
    std::string hillId, revision, units;
    int version = 1;
    std::uint32_t seed = 2027;
    std::filesystem::path heightmap; // Optional visual DEM, resolved relative to its environment file.
    std::filesystem::path winterScene; // Static venue and winter markings in hill-local coordinates.
    std::string treePrefab, towerPrefab, standPrefab;
    std::string inrunPrefab;
};

struct HillDefinition {
    std::string id, homologationId, revision, license, source;
    double k{}, hs{}, basePoints{}, pointsPerMeter{}, gateFactor{}, headFactor{}, tailFactor{};
    std::vector<ProfilePoint> inrun, landing, outrun;
    std::vector<Gate> gates;
    std::vector<WindZone> windZones;
    std::vector<DistanceMarker> measuredMarkers;
    std::optional<HillReference> reference;
    std::optional<EnvironmentProfile> environment;
    std::optional<int> defaultStartGate;
    const Gate& start_gate() const;
};

// Throws std::invalid_argument for invalid data. File errors include the path.
void validate(const HillDefinition& hill);
HillDefinition load_hill(const std::filesystem::path& path);

} // namespace ski::sim::hill
