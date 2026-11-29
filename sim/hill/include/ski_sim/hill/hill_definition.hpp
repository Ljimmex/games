#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace ski::sim::hill {

// Right-handed coordinates in metres: +x down the hill, +y up, +z across.
// Width spans the entire hill. Slope is dy/dx.
struct ProfilePoint { double x{}, y{}, width{}, slope{}; };
struct Gate { int number{}; double sInrunMeters{}; }; // arc length from the top of the inrun
struct WindZone { double startX{}, endX{}, weight{}; };
struct DistanceMarker { double x{}, distanceMeters{}; };

struct HillDefinition {
    std::string id, homologationId, revision, license, source;
    double k{}, hs{}, basePoints{}, pointsPerMeter{}, gateFactor{}, headFactor{}, tailFactor{};
    std::vector<ProfilePoint> inrun, landing, outrun;
    std::vector<Gate> gates;
    std::vector<WindZone> windZones;
    std::vector<DistanceMarker> measuredMarkers;
};

// Throws std::invalid_argument for invalid data. File errors include the path.
void validate(const HillDefinition& hill);
HillDefinition load_hill(const std::filesystem::path& path);

} // namespace ski::sim::hill
