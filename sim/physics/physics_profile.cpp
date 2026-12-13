#include "physics_profile.hpp"
#include "ski_sim/physics/jump_run.hpp"

#include <nlohmann/json.hpp>
#include <charconv>
#include <fstream>
#include <stdexcept>

namespace ski::sim::physics {
using Json = nlohmann::json;

Json physics_profile(const JumpConfig& c) {
    return {{"schemaVersion",1},{"id",c.profileId},{"revision",c.profileRevision},
            {"massKg",c.massKg},{"skiFriction",c.skiFriction},{"dragAreaM2",c.dragAreaM2},
            {"takeoffSkill",c.takeoffSkill},{"landingTicks",c.landingTicks},{"outrunTicks",c.outrunTicks},
            {"densityKgM3",c.aero.density},{"flightAreaM2",c.aero.area},{"pressureArmM",c.aero.pressureArm}};
}

void read_physics_profile(const Json& data, JumpConfig& config) {
    if (!data.is_object() || !data.at("schemaVersion").is_number_integer() ||
        data.at("schemaVersion") != 1 || data.size() != physics_profile({}).size())
        throw std::invalid_argument("Unsupported physics profile version or field count");
    auto c = config; // Only publish fully validated values, including on hot reload.
    c.profileId = data.at("id").get<std::string>();
    if (c.profileId.empty() || c.profileId.size()>24 ||
        c.profileId.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_") != std::string::npos)
        throw std::invalid_argument("Invalid physics profile id");
    auto integer = [&](const char* key, std::uint32_t limit) {
        const auto& v = data.at(key);
        if (!v.is_number_integer() || v < 1 || v > limit)
            throw std::invalid_argument(std::string("Invalid profile integer: ") + key);
        return v.get<std::uint32_t>();
    };
    auto number = [&](const char* key, double lo, double hi) {
        const auto& v = data.at(key);
        if (!v.is_number() || !(v >= lo && v <= hi))
            throw std::invalid_argument(std::string("Invalid profile parameter: ") + key);
        return v.get<double>();
    };
    c.profileRevision = integer("revision",UINT32_MAX);
    c.massKg = number("massKg",20.,200.);
    c.skiFriction = number("skiFriction",0.,.15);
    c.dragAreaM2 = number("dragAreaM2",0.,2.);
    c.takeoffSkill = number("takeoffSkill",0.,100.);
    c.landingTicks = integer("landingTicks",1200);
    c.outrunTicks = integer("outrunTicks",7200);
    c.aero.density = number("densityKgM3",.1,2.);
    c.aero.area = number("flightAreaM2",.01,3.);
    c.aero.pressureArm = number("pressureArmM",-.5,.5);
    config = std::move(c);
}

void RunOptions::apply_physics(bool reset) {
    if (!replay.empty()) {
        if (reset || !physicsFile.empty()) throw std::invalid_argument("Replay owns its physics profile");
        return;
    }
    auto& config = settings.config;
    if (reset) {
        read_physics_profile(physics_profile({}),config);
    } else if (!physicsFile.empty()) {
        std::ifstream input(physicsFile);
        if (!input) throw std::invalid_argument("Cannot open physics profile: " + physicsFile.string());
        read_physics_profile(Json::parse(input),config);
    }
}

// Include the numeric values so edits under an unchanged id cannot mix records.
std::string physics_key(const JumpConfig& config) {
    const auto bytes = Json::to_cbor(physics_profile(config));
    std::uint64_t hash = 14695981039346656037ull;
    for (auto byte : bytes) hash = (hash ^ byte) * 1099511628211ull;
    char hex[16];
    const auto end = std::to_chars(hex,hex+sizeof(hex),hash,16).ptr;
    return config.profileId + "@" + std::to_string(config.profileRevision) + "-" + std::string(hex,end);
}
} // namespace ski::sim::physics
