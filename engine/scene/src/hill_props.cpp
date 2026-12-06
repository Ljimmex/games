#include "hill_props.hpp"
#include "mesh_builders.hpp"
#include "sign_glyph.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <string_view>

namespace ski::scene {
namespace {
using namespace detail;
using namespace sim::hill;
using V = glm::vec3;

const V wood{0.40f, 0.23f, 0.12f};
const V wood_light{0.55f, 0.35f, 0.19f};
const V wood_dark{0.28f, 0.16f, 0.08f};
const V roof_snow{0.80f, 0.85f, 0.88f};
const V glass{0.05f, 0.09f, 0.13f};
const V steel{0.10f, 0.17f, 0.22f};
const V galv{0.66f, 0.71f, 0.75f};
const V concrete{0.44f, 0.45f, 0.43f};
const V red{0.80f, 0.11f, 0.11f};
const V white{0.90f, 0.91f, 0.90f};
const V lamp{0.98f, 0.95f, 0.80f};
const V fence_white{0.85f, 0.87f, 0.87f};
const V label_ink{0.93f, 0.95f, 0.93f};

// Wooden judge tower with a stone plinth, a glazed control room and a snow-
// covered gable roof, standing on the far side of the landing hill.
void judge_tower(MeshData& m, const HermiteSpline& landing, double x, int side) {
    const auto at = landing.sample(x);
    const double z = side * (at.width * .5 + 7.5);
    const V base{float(at.x), float(at.y) - .6f, float(z)};
    box(m, base, {5.0f, 1.6f, 5.0f}, concrete);
    box(m, base + V(0, 1.6f, 0), {5.2f, .18f, 5.2f}, concrete * .85f);

    const float wall = 1.78f, body = 5.6f, eave = wall + body;
    box(m, base + V(0, wall, 0), {4.2f, body, 4.2f}, wood);
    for (float y = wall + .35f; y < eave - .1f; y += .55f)
        box(m, base + V(0, y, 0), {4.26f, .06f, 4.26f}, wood_dark);

    const float wy = eave - 1.25f;
    for (int i = -1; i <= 1; ++i) {
        box(m, base + V(i * 1.25f, wy, 2.13f), {1.0f, 1.05f, .06f}, glass);
        box(m, base + V(2.13f, wy, i * 1.25f), {.06f, 1.05f, 1.0f}, glass);
    }
    box(m, base + V(0, eave - .2f, 2.5f), {5.0f, .10f, .10f}, galv);
    for (int i = -2; i <= 2; ++i)
        box(m, base + V(i * 1.15f, eave - .7f, 2.5f), {.06f, 1.0f, .06f}, galv);

    const float hx = 2.7f, hz = 2.8f, rise = 1.7f;
    const V p0{-hx, eave, -hz}, p1{hx, eave, -hz}, p2{hx, eave, hz}, p3{-hx, eave, hz};
    const V rs{0, eave + rise, -hz}, rn{0, eave + rise, hz};
    const auto T = [&](V v) { return base + v; };
    face(m, T(p0), T(p3), T(rn), T(rs), roof_snow);
    face(m, T(rs), T(rn), T(p2), T(p1), roof_snow);
    tri(m, T(p0), T(rs), T(p1), wood_dark);
    tri(m, T(p3), T(p2), T(rn), wood_dark);
    box(m, base + V(0, eave + rise, 0), {.22f, .16f, 2.f * hz}, roof_snow);
    box(m, base + V(1.3f, eave + rise - .4f, -.8f), {.5f, 1.4f, .5f}, concrete * .9f);

    for (int i = 0; i < 6; ++i)
        box(m, base + V(2.9f + i * .34f, i * .28f, -1.4f), {.36f, .28f, 1.6f}, concrete);
}

MeshData make_spectator() {
    MeshData m;
    const V pants{0.13f, 0.15f, 0.22f};
    const V coat{0.70f, 0.20f, 0.16f};
    const V skin{0.80f, 0.63f, 0.50f};
    const V hat{0.15f, 0.16f, 0.19f};
    box(m, {-0.10f, 0.f, 0.f}, {.15f, .46f, .19f}, pants);
    box(m, {0.10f, 0.f, 0.f}, {.15f, .46f, .19f}, pants);
    box(m, {0.f, .46f, 0.f}, {.46f, .56f, .27f}, coat);
    box(m, {-0.29f, .48f, 0.f}, {.12f, .50f, .19f}, coat);
    box(m, {0.29f, .48f, 0.f}, {.12f, .50f, .19f}, coat);
    box(m, {0.f, 1.02f, 0.f}, {.23f, .24f, .23f}, skin);
    box(m, {0.f, 1.24f, 0.f}, {.25f, .10f, .25f}, hat);
    return m;
}

// Covered wooden bleachers along the flat start of the outrun, with a seated
// crowd whose size and placement come from the environment seed.
void grandstand(MeshData& m, render::InstanceBatch& crowd, std::vector<render::Material>& materials,
                const HermiteSpline& out, std::uint32_t seed) {
    constexpr int rows = 8;
    constexpr double depth = 1.18, rise = 0.54, base_h = 0.42;
    const double x0 = out.min_x() + 4.0;
    const double x1 = std::min(out.max_x() - 4.0, out.min_x() + 30.0);
    const auto mid = out.sample(std::midpoint(x0, x1));
    const double z_front = -(mid.width * .5 + 2.6);
    const double top = base_h + (rows - 1) * rise;
    const double z_back = z_front - rows * depth - .2;

    for (double x = x0; x < x1;) {
        const double next = std::min(x + 3.0, x1);
        const auto a = out.sample(x), b = out.sample(next);
        const double gy = (a.y + b.y) * .5;
        for (int r = 0; r < rows; ++r) {
            const double z = z_front - r * depth;
            const double h = base_h + r * rise;
            box(m, {float(std::midpoint(x, next)), float(gy - .20), float(z - depth * .5)},
                {float(next - x) + .02f, float(h), float(depth)}, r % 2 ? concrete : concrete * .90f);
            box(m, {float(std::midpoint(x, next)), float(gy - .20 + h), float(z - depth * .5)},
                {float(next - x) + .04f, .12f, float(depth * 1.03)}, wood_light);
        }
        box(m, {float(std::midpoint(x, next)), float(gy - .3), float(z_back)},
            {float(next - x) + .02f, float(top + 1.9), .35f}, wood_dark);
        x = next;
    }

    for (double x = x0; x < x1;) {
        const double next = std::min(x + 3.0, x1);
        const auto a = out.sample(x), b = out.sample(next);
        const V f0{float(x), float(a.y + top + 2.6), float(z_front + .5)};
        const V f1{float(next), float(b.y + top + 2.6), float(z_front + .5)};
        const V b0{float(x), float(a.y + top + 3.7), float(z_back - .5)};
        const V b1{float(next), float(b.y + top + 3.7), float(z_back - .5)};
        face(m, f0, b0, b1, f1, roof_snow);
        face(m, f1, b1, b0, f0, roof_snow * .92f);
        x = next;
    }
    for (double x = x0 + 1.0; x <= x1; x += 5.0) {
        const auto a = out.sample(std::min(x, x1));
        box(m, {float(a.x), float(a.y - .2), float(z_back)},
            {.16f, float(top + 3.9), .16f}, galv);
    }

    crowd.mesh = make_spectator();
    const auto material_base = static_cast<std::uint32_t>(materials.size());
    for (int i = 0; i < 4; ++i) {
        const float warm = 0.92f + 0.03f * float(i);
        materials.push_back({{warm, 1.f, 1.f + 0.02f * float(i), 1.f}, {0.f, 0.f, 1.f, 1.f}});
    }
    std::mt19937 rng(seed ^ 0x5eed1234u);
    const auto unit = [&] { return float(rng() >> 8) / 16777216.f; };
    for (int r = 0; r < rows; ++r) {
        const double z = z_front - r * depth + .12;
        const double h = base_h + r * rise + .12;
        for (double x = x0 + .6; x < x1 - .3; x += .82) {
            if (unit() < .16f) continue;
            const auto a = out.sample(x);
            const V at{float(x + (unit() - .5f) * .28f), float(a.y - .20 + h),
                       float(z + (unit() - .5f) * .18f)};
            auto t = glm::translate(glm::mat4(1.f), at);
            t = glm::rotate(t, (unit() - .5f) * .5f, V(0, 1, 0));
            t = glm::scale(t, V(1.16f + .20f * unit()));
            crowd.instances.push_back({t, material_base + static_cast<std::uint32_t>(rng() % 4)});
        }
    }
}

void floodlight(MeshData& m, const HermiteSpline& landing, double x, int side) {
    const auto p = landing.sample(x);
    const double z = side * (p.width * .5 + 16.0);
    const V base{float(p.x), float(p.y) - .5f, float(z)};
    constexpr float h = 24.f;
    box(m, base, {1.5f, 1.2f, 1.5f}, concrete);
    box(m, base + V(0, .9f, 0), {.72f, h, .72f}, galv);
    box(m, base + V(0, h - .8f, 0), {4.4f, .26f, .72f}, galv);
    for (int i = -1; i <= 1; ++i) {
        box(m, base + V(float(i) * 1.35f, h - 1.5f, 0), {1.2f, 1.0f, .6f}, steel);
        box(m, base + V(float(i) * 1.35f, h - 1.5f, .34f), {1.02f, .82f, .10f}, lamp);
    }
}

void wind_flag(MeshData& m, const HermiteSpline& landing, double x, int side, bool red_flag) {
    const auto p = landing.sample(x);
    const double z = side * (p.width * .5 + 1.8);
    const V base{float(p.x), float(p.y) - .3f, float(z)};
    constexpr float h = 6.5f;
    box(m, base, {.10f, h, .10f}, galv);
    const V top{base.x, base.y + h - .1f, base.z};
    const V mid{base.x, base.y + h - 1.1f, base.z};
    const V tip{base.x + 2.2f, base.y + h - .55f, base.z};
    const V seam = glm::mix(mid, top, .38f);
    tri(m, top, seam, tip, red_flag ? red : white);
    tri(m, seam, mid, tip, red_flag ? white : red);
}

void back_fence(MeshData& m, const HermiteSpline& landing, int side) {
    constexpr double off = 2.8;
    const auto station = [&](double x) {
        const auto p = landing.sample(x);
        return V{float(p.x), float(p.y), float(side * (p.width * .5 + off))};
    };
    for (double x = landing.min_x(); x < landing.max_x();) {
        const double next = std::min(x + 4.0, landing.max_x());
        const V a = station(x), b = station(next);
        box(m, a + V(0, -.3f, 0), {.13f, 2.5f, .13f}, wood_dark);
        for (const float y : {.75f, 1.5f, 2.15f}) {
            const V a0 = a + V(0, y, 0), b0 = b + V(0, y, 0);
            face(m, a0, b0, b0 + V(0, .12f, 0), a0 + V(0, .12f, 0), fence_white);
        }
        x = next;
    }
    const V end = station(landing.max_x());
    box(m, end + V(0, -.3f, 0), {.13f, 2.5f, .13f}, wood_dark);
}

// Glyphs laid flat on the landing, running downhill so they read from the side
// camera. The vertical stroke points across the hill, the word along +x.
void hill_label(MeshData& m, const HillProfile& profile, double x_start, float z_center,
                float pixel, std::string_view text) {
    const auto& landing = profile.landing();
    for (int i = 0; i < static_cast<int>(text.size()); ++i) {
        const auto rows = glyph(text[static_cast<std::size_t>(i)]);
        for (int row = 0; row < 5; ++row)
            for (int col = 0; col < 3; ++col) {
                if (!(rows[row] & (1u << col))) continue;
                const double x0 = x_start + (text.size() * 4 - 1 - (i * 4 + col)) * pixel;
                const double x1 = x0 + pixel;
                const double z0 = z_center + (2 - row) * pixel;
                const double z1 = z0 + pixel;
                const double y0 = landing.sample(x0).y + .03;
                const double y1 = landing.sample(x1).y + .03;
                const V a{float(x0), float(y0), float(z0)};
                const V b{float(x1), float(y1), float(z0)};
                const V c{float(x1), float(y1), float(z1)};
                const V d{float(x0), float(y0), float(z1)};
                face(m, a, d, c, b, label_ink);
            }
    }
}
} // namespace

void add_stadium_props(render::SceneData& scene, const HillProfile& profile, std::uint32_t seed) {
    auto& mesh = scene.terrain;
    const auto& landing = profile.landing();
    const auto& outrun = profile.outrun();

    judge_tower(mesh, landing, std::lerp(landing.min_x(), landing.max_x(), .41), -1);
    back_fence(mesh, landing, -1);
    for (int i = 0; i < 5; ++i)
        floodlight(mesh, landing, std::lerp(landing.min_x(), landing.max_x(), (i + .5) / 5.), -1);
    for (int i = 0; i < 4; ++i)
        wind_flag(mesh, landing, std::lerp(landing.min_x(), landing.max_x(), .22 + .19 * i), -1,
                  (i % 2) == 0);
    constexpr std::string_view label = "ZAKOPANE";
    const double label_width = label.size() * 4 * 1.05;
    const double label_x = std::min(55.0, std::max(landing.min_x() + 2.,
                                                   landing.max_x() - label_width - 2.));
    const float label_pixel = static_cast<float>(std::min(1.05, (landing.max_x() - label_x - 2.) /
                                                                static_cast<double>(label.size() * 4)));
    hill_label(mesh, profile, label_x, -2.0f, label_pixel, label);

    render::InstanceBatch crowd;
    grandstand(mesh, crowd, scene.materials, outrun, seed);
    if (!crowd.instances.empty()) scene.instance_batches.push_back(std::move(crowd));
}
} // namespace ski::scene
