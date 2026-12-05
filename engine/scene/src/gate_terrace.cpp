#include "gate_terrace.hpp"
#include "ski_scene/start_seat.hpp"
#include "mesh_builders.hpp"
#include "sign_glyph.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <string>

namespace ski::scene {
namespace {
using namespace detail;
using namespace sim::hill;
const V deck{.085f, .156f, .088f}, tread{.066f, .132f, .069f}, riser{.055f, .063f, .064f};
const V screen{.060f, .137f, .074f}, rail{.32f, .35f, .35f}, enamel{.84f, .85f, .81f};
const V channel{.090f, .108f, .117f}, ceramic{.50f, .56f, .58f};

// Coordinates relative to the homologated edge, keeping all furniture outside the ski lane.
V edge(const ProfilePoint& p, double offset, double height, int side) {
    return pt(p, height, side * (p.width * .5 + offset));
}

void wall(MeshData& m, const ProfilePoint& a, const ProfilePoint& b, double offset, double bottom, double top,
          int side, V color) {
    V al = edge(a, offset, bottom, side), bl = edge(b, offset, bottom, side);
    V ah = edge(a, offset, top, side), bh = edge(b, offset, top, side);
    face(m, al, bl, bh, ah, color);
}

void step(MeshData& m, const HermiteSpline& in, double left, double right, double inner, double outer,
          int side, V finish, double drop = 0.) {
    const auto a = in.sample(left), b = in.sample(right);
    // The top is level, the underside follows the inrun continuously.
    const float top = float(in.sample(std::midpoint(left, right)).y - .12 - drop);
    V ai = edge(a, inner, -.53-drop, side), ao = edge(a, outer, -.53-drop, side);
    V bi = edge(b, inner, -.53-drop, side), bo = edge(b, outer, -.53-drop, side);
    V ti{ai.x, top, ai.z}, to{ao.x, top, ao.z}, ui{bi.x, top, bi.z}, uo{bo.x, top, bo.z};
    if (side > 0)
        face(m, ti, to, uo, ui, finish);
    else
        face(m, to, ti, ui, uo, finish);
    face(m, bi, bo, uo, ui, riser);
    face(m, ao, bo, uo, to, riser);
}

void number_plate(MeshData& m, V center, int number, float rise) {
    const auto digits = std::to_string(number);
    const float pixel = std::min(.032f, rise / 8.f), border = pixel * .65f;
    const float width = (4 * digits.size() - 1) * pixel;
    // The approaching climber looks uphill (-X), with -Z to their right.
    auto paint = [&](float x, float y, float w, float h, float z, V color) {
        V a = center + V(z, y, -x);
        face(m, a, a + V(0, 0, -w), a + V(0, h, -w), a + V(0, h, 0), color);
    };
    paint(-width * .5f - border, -2.5f * pixel - border, width + 2 * border, 5 * pixel + 2 * border, 0,
          enamel);
    for (size_t i = 0; i < digits.size(); ++i) {
        auto rows = glyph(digits[i]);
        for (int row = 0; row < 5; ++row)
            for (int col = 0; col < 3; ++col)
                if (rows[row] & (4u >> col))
                    paint(-width * .5f + (4 * i + col) * pixel, (1.5f - row) * pixel, pixel, pixel, .002f,
                          V(.014f));
    }
}

// The open wire fence on the camera side differs from the continuous wind panels across the track.
void mesh_bay(MeshData& m, const ProfilePoint& a, const ProfilePoint& b, double offset, float drop) {
    constexpr int diamonds = 30, diagonal = 8;
    constexpr float height = .77f;
    const float bottom = -.17f - drop;
    auto vertex = [&](float u, float v) {
        return glm::mix(edge(a, offset, 0, 1), edge(b, offset, 0, 1), u) + V(0, bottom + height * v, 0);
    };
    for (int dir : {-1, 1}) {
        for (int col = -diagonal; col < diamonds + diagonal; ++col) {
            float start = float(col) / diamonds, dx = float(dir * diagonal) / diamonds;
            float t0 = std::clamp(std::min(-start / dx, (1 - start) / dx), 0.f, 1.f);
            float t1 = std::clamp(std::max(-start / dx, (1 - start) / dx), 0.f, 1.f);
            if (t1 <= t0)
                continue;
            V from = vertex(start + t0 * dx, t0), to = vertex(start + t1 * dx, t1);
            V wire{0, .0055f, 0};
            face(m, from, to, to + wire, from + wire, rail);
        }
    }
    wall(m, a, b, offset, bottom - .03, bottom, 1, rail);
    wall(m, a, b, offset, bottom + height, bottom + height + .033, 1, rail);
}
} // namespace

void add_gate_terrace(MeshData& mesh, const HillProfile& profile, const HillDefinition& definition) {
    const auto& in = profile.inrun();
    const auto& gates = definition.gates;
    for (auto surface : {Surface::Inrun, Surface::Takeoff}) {
        const auto range = mesh.surfaces[static_cast<std::size_t>(surface)];
        for (auto i = range.first; i < range.first + range.count; ++i) {
            auto& v = mesh.vertices[mesh.indices[i]];
            v.color = deck;
            v.packed_snow = 0;
        }
    }
    double lowest = in.min_x();
    for (const auto& gate : gates)
        lowest = std::max(lowest, profile.inrun_x_at_s(gate.sInrunMeters));
    const double terrace_end = std::min(in.max_x(), lowest + 4.0);
    constexpr double aisle = .62, platform = 2.12;
    constexpr float service_drop = .30f;
    for (double x = in.min_x(); x < in.max_x();) {
        const auto a = in.sample(x);
        const double next = std::min(x < terrace_end ? terrace_end : in.max_x(), x + .50);
        const auto b = in.sample(next);
        if (x < terrace_end)
            wall(mesh, a, b, .035, -.38, .22, 1, riser);
        for (int side : {-1, 1}) {
            wall(mesh, a, b, 0, -.52, .012, side, riser);
            auto strip = [&](double z, double half, double h, V color) {
                face(mesh, pt(a, h, z - half), pt(a, h, z + half), pt(b, h, z + half), pt(b, h, z - half),
                     color);
            };
            const double z = side * .14;
            strip(z, .064, .012, channel);
            strip(z - .055, .009, .019, ceramic);
            strip(z + .055, .009, .019, ceramic);
        }
        const double mid = std::midpoint(x, next);
        step(mesh, in, x, mid, .06, aisle, -1, riser);
        step(mesh, in, mid, next, .06, aisle, -1, riser);
        if (x < terrace_end) {
            step(mesh, in, x, mid, platform, platform + aisle, 1, riser, service_drop);
            step(mesh, in, mid, next, platform, platform + aisle, 1, riser, service_drop);
        }
        x = next;
    }
    // Align broad gate treads to each actual sporting station, including the end gates.
    std::vector<std::pair<double,int>> stations;
    for (const auto& gate : gates)
        stations.emplace_back(profile.inrun_x_at_s(gate.sInrunMeters), gate.number);
    std::sort(stations.begin(),stations.end());
    auto tread_end = [&](size_t i) {
        return i+1 < stations.size() ? std::midpoint(stations[i].first,stations[i+1].first)
                                    : std::min(terrace_end, stations[i].first+.26);
    };
    double x = in.min_x();
    for (size_t i=0; i<stations.size(); ++i) {
        const double next = tread_end(i);
        if (next > x) {
            step(mesh,in,x,next,.04,platform,1,tread);
            const double after = i+1 < stations.size() ? tread_end(i+1) : std::min(terrace_end,next+.52);
            const auto upper = in.sample(std::midpoint(x,next));
            const auto lower = in.sample(std::midpoint(next,after));
            const float rise = float(upper.y-lower.y);
            if (rise > .03f) {
                auto centre=edge(in.sample(next), .42, 0, 1);
                centre.x += .003f;
                centre.y = float(upper.y)-.12f-rise*.5f;
                number_plate(mesh,centre,stations[i].second,rise);
            }
        }
        x=next;
    }
    while (x < in.max_x()) {
        bool wide = x < terrace_end;
        double next = std::min(wide ? terrace_end : in.max_x(), x + (wide ? .52 : .28));
        step(mesh, in, x, next, .04, wide ? platform : aisle, 1, wide ? tread : riser);
        x = next;
    }
    for (double begin = in.min_x(); begin < in.max_x();) {
        const bool at_gates = begin < terrace_end;
        const double next = std::min(at_gates ? terrace_end : in.max_x(), begin + 2.35);
        auto a = in.sample(begin), b = in.sample(next);
        const double outer = at_gates ? platform + aisle : aisle;
        const float drop = at_gates ? service_drop : 0.f;
        const double top = at_gates ? 1.32 : .76;
        wall(mesh, a, b, aisle - .03, -.35, top, -1, screen);
        wall(mesh, a, b, aisle - .03, top, top + .033, -1, rail);
        box(mesh, edge(a, aisle - .03, -.31, -1), {.055, top + .35, .065}, rail);
        mesh_bay(mesh, a, b, outer, drop);
        const double deck_edge = at_gates ? platform : aisle;
        box(mesh, pt(a, -.52, (deck_edge - aisle) * .5), {.10, .11, a.width + deck_edge + aisle}, rail);
        box(mesh, edge(a, outer, -.50-drop, 1), {.057, 1.15, .064}, rail);
        if (next == terrace_end || next == in.max_x())
            box(mesh, edge(b, outer, -.50-drop, 1), {.057, 1.15, .064}, rail);
        begin = next;
    }
    if (!gates.empty()) {
        const auto beam = start_seat(profile, definition.start_gate());
        const auto& seat = beam.station;
        // The beam projects from the far upright to just beyond the seated athlete.
        const double mount = -seat.width * .5 - .18;
        constexpr double end = .26;
        box(mesh, pt(seat, beam.deck_height, std::midpoint(mount,end)),
            {.17, StartSeat::thickness, end-mount}, V(.30,.21,.14));
        // A narrow white gate standard directly behind the athlete.
        box(mesh, edge(seat, .18, -.21, -1), {.30, 1.65, .075}, enamel);
        box(mesh, edge(seat, .135, .87, -1), {.22, .065, .016}, V(.09, .18, .32));
    }
}
} // namespace ski::scene
