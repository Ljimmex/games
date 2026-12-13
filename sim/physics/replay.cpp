#include "ski_sim/physics/jump_run.hpp"

#include "physics_profile.hpp"
#include <nlohmann/json.hpp>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace ski::sim::physics {
namespace {
using Json = nlohmann::json;
constexpr unsigned format_version = 2;
constexpr unsigned physics_version = 7;

void check(bool valid) {
    if (!valid) throw std::invalid_argument("Invalid or incompatible jump replay");
}

double real(const Json& value) {
    const auto v = value.get<double>();
    check(std::isfinite(v));
    return v;
}

template<class T>
T index(const Json& value, std::uint64_t max) {
    check(value.is_number_unsigned() && value.get<std::uint64_t>() <= max);
    return static_cast<T>(value.get<std::uint64_t>());
}

Json vector(glm::dvec3 v) { return {v.x,v.y,v.z}; }
glm::dvec3 read_vector(const Json& row) {
    check(row.is_array() && row.size() == 3);
    return {real(row.at(0)), real(row.at(1)), real(row.at(2))};
}

Json settings_json(const RunSettings& settings) {
    const auto& c = settings.config;
    const auto& w = c.weather;
    Json shelters = Json::array();
    for (const auto& z : w.shelters) shelters.push_back({z.startX,z.endX,z.reduction});
    return {{"mode",settings.mode},{"ai",settings.ai},{"skill",settings.skill},{"pressure",settings.pressure},
            {"gate",c.gateNumber},{"profile",physics_profile(c)},
            {"baseWind",vector(c.windMps)},{"seed",w.seed},{"gust",w.gustMps},
            {"turbulence",w.turbulenceMps},{"shelters",std::move(shelters)}};
}

RunSettings read_settings(const Json& j, bool legacy) {
    RunSettings s;
    s.mode = index<Difficulty>(j.at("mode"),2);
    s.ai = j.at("ai").get<bool>();
    s.skill = real(j.at("skill"));
    s.pressure = real(j.at("pressure"));
    auto& c = s.config;
    c.gateNumber = j.at("gate").get<int>();
    if (legacy) {
        c.skiFriction = real(j.at("friction"));
        c.massKg = real(j.at("mass"));
        c.dragAreaM2 = real(j.at("dragArea"));
        c.landingTicks = index<std::uint32_t>(j.at("landingTicks"),UINT32_MAX);
        c.outrunTicks = index<std::uint32_t>(j.at("outrunTicks"),UINT32_MAX);
        c.takeoffSkill = real(j.at("takeoffSkill"));
    } else read_physics_profile(j.at("profile"),c);
    c.windMps = read_vector(j.at("baseWind"));
    c.weather.seed = index<std::uint32_t>(j.at("seed"),UINT32_MAX);
    c.weather.gustMps = real(j.at("gust"));
    c.weather.turbulenceMps = real(j.at("turbulence"));
    for (const auto& z : j.at("shelters"))
        c.weather.shelters.push_back({real(z.at(0)),real(z.at(1)),real(z.at(2))});
    return s;
}

Json sample_json(const JumpSnapshot& s) {
    const auto& p = s.pose;
    Json data = {s.tick,s.state,vector(s.position),vector(s.velocity),s.pitch,s.balance,
                 p.extension,p.skiPitch,p.skiSpread,p.bank,p.footStagger,p.fallProgress,p.impactCompression,
                 p.skiYaw,p.supportLift,p.landingBlend,p.legReserve};
    const auto joint = [&](JointState j) { data.push_back(j.angle); data.push_back(j.angularVelocity); };
    for (auto j : {p.bodyLean,p.hip,p.knee,p.neck,p.arm,p.flightBlend}) joint(j);
    for (const auto& ski : p.skis) { joint(ski.pitch); joint(ski.yaw); joint(ski.roll); }
    return data;
}

JumpSnapshot read_sample(const Json& row) {
    const auto tick = index<std::uint64_t>(row.at(0),UINT64_MAX);
    JumperPose p;
    size_t i = 6;
    for (auto* v : {&p.extension,&p.skiPitch,&p.skiSpread,&p.bank,&p.footStagger,&p.fallProgress,
                    &p.impactCompression,&p.skiYaw,&p.supportLift,&p.landingBlend,&p.legReserve})
        *v = real(row.at(i++));
    auto joint = [&]() { return JointState{real(row.at(i++)), real(row.at(i++))}; };
    for (auto* j : {&p.bodyLean,&p.hip,&p.knee,&p.neck,&p.arm,&p.flightBlend}) *j = joint();
    for (auto& ski : p.skis) ski = {joint(),joint(),joint()};
    check(i == row.size());
    return {tick,tick*fixed_dt,index<JumpState>(row.at(1),8),read_vector(row.at(2)),
            read_vector(row.at(3)),real(row.at(4)),real(row.at(5)),p};
}

Json tick_json(const TickInput& t) {
    const auto& i = t.input;
    Json row = {t.state,i.start,i.telemark,i.cancel,i.pitch,i.balance,i.takeoff,
                i.skiSpread,i.parallelLanding,i.reverseTelemark,i.takeoffFoot};
    if (t.wind) {
        row.push_back(vector(t.wind->local));
        row.push_back(t.wind->measuredHeadwind);
    }
    return row;
}

TickInput read_tick(const Json& row, std::uint64_t tick) {
    check(row.size() == 11 || row.size() == 13);
    TickInput t{tick,index<JumpState>(row.at(0),8),
        {row.at(1).get<bool>(),row.at(2).get<bool>(),row.at(3).get<bool>(),real(row.at(4)),
         real(row.at(5)),row.at(6).get<bool>(),real(row.at(7)),row.at(8).get<bool>(),
         row.at(9).get<bool>(),index<TakeoffFoot>(row.at(10),2)}};
    check(std::abs(t.input.pitch)<=1. && std::abs(t.input.balance)<=1. && std::abs(t.input.skiSpread)<=1.);
    if (row.size()==13) t.wind = WindSample{read_vector(row.at(11)),real(row.at(12))};
    return t;
}
}

void JumpRun::save(const std::filesystem::path& path) const {
    if (!recording_) throw std::logic_error("Recording is disabled");
    Json data = {{"format",format_version},{"physics",physics_version},{"hz",120},
                 {"hill",hill_id_},{"revision",revision_},{"category",record_key()},
                 {"settings",settings_json(settings_)},{"inputs",Json::array()},
                 {"samples",Json::array()},{"events",Json::array()}};
    for (const auto& tick : sim_.input_log()) data["inputs"].push_back(tick_json(tick));
    for (const auto& s : samples_) data["samples"].push_back(sample_json(s));
    if (samples_.back().tick != sim_.snapshot().tick) data["samples"].push_back(sample_json(sim_.snapshot()));
    for (const auto& e : sim_.events()) data["events"].push_back({e.tick,e.type,e.from,e.to});
    const auto bytes = Json::to_cbor(data);
    std::ofstream out(path,std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out) throw std::runtime_error("Cannot write jump replay: " + path.string());
}

JumpReplay JumpReplay::load(const std::filesystem::path& path, const hill::HillDefinition& hill) {
    std::ifstream in(path,std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open jump replay: " + path.string());
    const auto data = Json::from_cbor(in);
    const bool legacy = data.at("format")==1;
    check((legacy || data.at("format")==format_version) && data.at("physics")==physics_version && data.at("hz")==120 &&
          data.at("hill")==hill.id && data.at("revision")==hill.revision);
    JumpReplay r;
    r.settings = read_settings(data.at("settings"),legacy);
    for (const auto& row : data.at("inputs"))
        r.ticks.push_back(read_tick(row,r.ticks.size()+1));
    for (const auto& row : data.at("samples")) {
        const auto s = read_sample(row);
        check(r.samples.empty() ? s.tick==0 : s.tick>r.samples.back().tick && s.tick<=r.samples.back().tick+4);
        r.samples.push_back(s);
    }
    check(!r.samples.empty() && r.samples.back().tick==r.ticks.size());
    for (const auto& row : data.at("events"))
        r.events.push_back({index<std::uint64_t>(row.at(0),r.ticks.size()),index<JumpEventType>(row.at(1),1),
                            index<JumpState>(row.at(2),8),index<JumpState>(row.at(3),8)});
    return r;
}
} // namespace ski::sim::physics
