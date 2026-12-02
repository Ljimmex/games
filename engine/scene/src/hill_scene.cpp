#include "ski_scene/hill_scene.hpp"
#include "mesh_builders.hpp"
#include "landscape.hpp"
#include "ski_scene/hill_environment.hpp"
#include <glm/geometric.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <string>
#include <string_view>

namespace ski::scene {
namespace {
using namespace sim::hill;
using namespace detail;
using V = glm::vec3;
const V snow{.78,.83,.85}, ice{.59,.70,.73}, steel{0.09, 0.17, 0.22};
const V galv{0.68, 0.72, 0.76};
const V timber{0.44, 0.23, 0.11}, red{0.92, 0.045, 0.05}, blue{.095,.20,.29};
const V pine{0.045, 0.22, 0.16}, rock{0.22, 0.31, 0.34};
const V safety{0.10, 0.58, 0.24};

// 3 x 5 pixel glyphs used by the distance boards. Each row holds three bits,
// most significant bit on the left.
std::array<unsigned, 5> glyph(char c) {
    switch (c) {
    case '0': return {0b111, 0b101, 0b101, 0b101, 0b111};
    case '1': return {0b010, 0b110, 0b010, 0b010, 0b111};
    case '2': return {0b111, 0b001, 0b111, 0b100, 0b111};
    case '3': return {0b111, 0b001, 0b111, 0b001, 0b111};
    case '4': return {0b101, 0b101, 0b111, 0b001, 0b001};
    case '5': return {0b111, 0b100, 0b111, 0b001, 0b111};
    case '6': return {0b111, 0b100, 0b111, 0b101, 0b111};
    case '7': return {0b111, 0b001, 0b001, 0b001, 0b001};
    case '8': return {0b111, 0b101, 0b111, 0b101, 0b111};
    case '9': return {0b111, 0b101, 0b111, 0b001, 0b111};
    case 'K': return {0b101, 0b101, 0b110, 0b101, 0b101};
    case 'H': return {0b101, 0b101, 0b111, 0b101, 0b101};
    case 'S': return {0b011, 0b100, 0b010, 0b001, 0b110};
    case 'A': return {0b010, 0b101, 0b111, 0b101, 0b101};
    case 'E': return {0b111, 0b100, 0b110, 0b100, 0b111};
    case 'N': return {0b101, 0b111, 0b111, 0b101, 0b101};
    case 'O': return {0b111, 0b101, 0b101, 0b101, 0b111};
    case 'P': return {0b111, 0b101, 0b111, 0b100, 0b100};
    case 'T': return {0b111, 0b010, 0b010, 0b010, 0b010};
    case 'Z': return {0b111, 0b001, 0b010, 0b100, 0b111};
    default: return {0, 0, 0, 0, 0};
    }
}

// A small board with readable glyphs facing the default +z side camera.
void board(MeshData& mesh, V foot, std::string_view text, V ink, float pixel) {
    const int columns = static_cast<int>(text.size()) * 4 - 1;
    if (columns <= 0) return;
    const float width = columns * pixel + 2.f * pixel;
    const float height = 5.f * pixel + 2.f * pixel;
    box(mesh, foot + V(0, .4f, 0), {pixel, .8f, pixel}, steel);
    const V centre = foot + V(0, .8f + height * .5f, 0);
    box(mesh, centre, {width, height, .1f}, ink);
    for (int i = 0; i < static_cast<int>(text.size()); ++i) {
        const auto rows = glyph(text[static_cast<std::size_t>(i)]);
        for (int row = 0; row < 5; ++row)
            for (int col = 0; col < 3; ++col) {
                if (!(rows[row] & (1u << (2 - col)))) continue;
                const float px = ((columns - 1) * .5f - (i * 4 + col)) * pixel;
                const float py = (2 - row) * pixel;
                box(mesh, centre + V(px, py, .07f), {pixel * .82f, pixel * .82f, .03f}, snow);
            }
    }
}

// Flat text painted on a panel that faces the +z side camera.
void flat_text(MeshData& mesh, V centre, std::string_view text, V ink, float pixel, float z) {
    const int columns = static_cast<int>(text.size()) * 4 - 1;
    if (columns <= 0) return;
    for (int i = 0; i < static_cast<int>(text.size()); ++i) {
        const auto rows = glyph(text[static_cast<std::size_t>(i)]);
        for (int row = 0; row < 5; ++row)
            for (int col = 0; col < 3; ++col) {
                if (!(rows[row] & (1u << (2 - col)))) continue;
                const float px = ((columns - 1) * .5f - (i * 4 + col)) * pixel;
                const float py = (2 - row) * pixel;
                box(mesh, centre + V(px, py, z), {pixel * .84f, pixel * .84f, .03f}, ink);
            }
    }
}

// Small numbered plate mounted on the inrun edge, facing the side camera.
void gate_plate(MeshData& mesh, V foot, int number, V ink, V background, float pixel) {
    const std::string text = std::to_string(number);
    const int columns = static_cast<int>(text.size()) * 4 - 1;
    const float width = columns * pixel + 2.f * pixel;
    const float height = 5.f * pixel + 2.f * pixel;
    const V centre = foot + V(0, height * .5f, 0);
    box(mesh, centre, {width, height, .07f}, background);
    flat_text(mesh, centre + V(0, 0, .06f), text, ink, pixel, 0.f);
}

// Start banner standing behind the active gate on the left side.
void start_banner(MeshData& mesh, const HillProfile& p, const HillDefinition& def) {
    const auto& inrun = p.inrun();
    const double x = std::clamp(p.inrun_x_at_s(def.gates.front().sInrunMeters) - 2.4,
                                inrun.min_x(), inrun.max_x());
    const auto at = inrun.sample(x);
    const V base = pt(at, 0., -(at.width * .5 + 2.2));
    for (const double dx : {-1.7, 1.7})
        box(mesh, base + V(static_cast<float>(dx), 1.0f, 0), {.10, 6.0, .10}, galv);
    const V centre = base + V(0, 2.7f, 0);
    box(mesh, centre, {4.0, 1.40, .10}, snow);
    box(mesh, centre + V(0, .60f, .06f), {3.9, .22, .05}, blue);
    flat_text(mesh, centre + V(0, -.06f, .10f), "ZAKOPANE", blue, .11f, 0.f);
}

// DSJ4-style inrun furniture: numbered gate plates, the release beam at the
// active gate, and a snow-covered boardwalk with posts and rails.
void inrun_furniture(MeshData& mesh, const HillProfile& p, const HillDefinition& def) {
    const auto& inrun = p.inrun();
    for (const auto& gate : def.gates) {
        const auto at = inrun.sample(p.inrun_x_at_s(gate.sInrunMeters));
        const float half = static_cast<float>(at.width * .5);
        const V post = pt(at, -.55, -(half + .55));
        box(mesh, post + V(0, .60, 0), {.07, 1.20, .07}, galv);
        gate_plate(mesh, post + V(0, 1.15, 0), gate.number, snow, blue, .06f);
    }
    const auto active = def.gates.front();
    const auto at = inrun.sample(p.inrun_x_at_s(active.sInrunMeters));
    const float half = static_cast<float>(at.width * .5);
    for (const int side : {-1, 1}) {
        const V base = pt(at, 0., side * (half + .14));
        box(mesh, base + V(0, .02, 0), {.36, .05, .36}, steel);
        box(mesh, base + V(0, .50, 0), {.13, 1.00, .13}, galv);
        box(mesh, base + V(0, .58, 0), {.18, .16, .18}, timber);
    }
    box(mesh, pt(at, .58, 0.), {.16, .13, 2.f * (half + .16)}, galv);
    box(mesh, pt(at, .72, 0.), {.10, .16, .40}, timber);
    for (const int side : {-1}) {
        constexpr double inner = .55, outer = 1.75;
        for (double x = inrun.min_x(); x < inrun.max_x();) {
            const double next = std::min(x + 2.5, inrun.max_x());
            const auto a = inrun.sample(x), b = inrun.sample(next);
            const double ia = side * (a.width * .5 + inner), oa = side * (a.width * .5 + outer);
            const double ib = side * (b.width * .5 + inner), ob = side * (b.width * .5 + outer);
            face(mesh, pt(a, -.55, ia), pt(a, -.55, oa), pt(b, -.55, ob), pt(b, -.55, ib), timber);
            face(mesh, pt(a, -.55, oa), pt(b, -.55, ob), pt(b, -.97, ob), pt(a, -.97, oa), timber);
            x = next;
        }
        for (double x = inrun.min_x(); x <= inrun.max_x(); x += 2.5) {
            const auto point = inrun.sample(x);
            const double z = side * (point.width * .5 + outer - .05);
            box(mesh, pt(point, .22, z), {.07, 1.60, .07}, galv);
        }
        for (double x = inrun.min_x(); x < inrun.max_x();) {
            const double next = std::min(x + 2.5, inrun.max_x());
            const auto a = inrun.sample(x), b = inrun.sample(next);
            const double za = side * (a.width * .5 + outer - .05), zb = side * (b.width * .5 + outer - .05);
            for (const double y : {.55, 1.0}) {
                const V al = pt(a, y - .03, za), ah = pt(a, y + .03, za);
                const V bl = pt(b, y - .03, zb), bh = pt(b, y + .03, zb);
                face(mesh, ah, al, bl, bh, galv);
            }
            x = next;
        }
    }
}

void tree(MeshData& m, V base, float h) {
    box(m, base, {h * .09f, h * .32f, h * .09f}, timber);
    for (int tier = 0; tier < 3; ++tier) {
        float radius = h * (.28f - .06f * tier);
        V centre = base + V(0, h * (.18f + .22f * tier), 0);
        V top = centre + V(0, h * .4f, 0);
        for (int side = 0; side < 6; ++side) {
            const auto corner = [&](int i) {
                float a = i * 1.04719755f;
                return centre + V(radius * std::cos(a), 0, radius * std::sin(a));
            };
            // Two sloping faces form each tier, capped with a dusting of snow.
            V a = corner(side + 1), b = corner(side);
            V u = glm::mix(a, top, .64f), v = glm::mix(b, top, .64f);
            face(m, a, b, v, u, pine * (.85f + .13f * tier));
            face(m, u, v, top, top, snow);
        }
    }
}

void longitudinal(MeshData& m, const HermiteSpline& spline, bool inrun) {
    auto a = spline.knots().front();
    for (const auto& knot : spline.knots()) {
        const double start = a.x;
        const int count = static_cast<int>(std::ceil(knot.x - start));
        for (int i = 1; i <= count; ++i) {
            const auto b = spline.sample(std::lerp(start, knot.x, double(i) / count));
            for (int side : {-1, 1}) {
                const double za = side * a.width * .5, zb = side * b.width * .5;
                // Vertical fascia and the snow-covered ground outside the course.
                double apron = inrun ? 1.3 : 14.;
                double drop = inrun ? .65 : .3;
                auto innerA = pt(a, -drop, za), outerA = pt(a, -drop, za + side * apron);
                auto innerB = pt(b, -drop, zb), outerB = pt(b, -drop, zb + side * apron);
                if (side > 0)
                    face(m, innerA, outerA, outerB, innerB, snow * .84f);
                else
                    face(m, outerA, innerA, innerB, outerB, snow * .84f);
                face(m, pt(a, -drop, za), pt(b, -drop, zb), pt(b, .18, zb), pt(a, .18, za),
                     inrun ? steel : blue);
                if (!inrun) {
                    face(m, pt(a, -drop, za + side * apron), pt(b, -drop, zb + side * apron),
                         pt(b, -3, zb + side * (apron - 1)), pt(a, -3, za + side * (apron - 1)), rock);
                } else {
                    double centre = side * std::min(.14, a.width * .22);
                    double next = side * std::min(.14, b.width * .22);
                    face(m, pt(a, .035, centre - .061), pt(a, .035, centre + .061), pt(b, .035, next + .061),
                         pt(b, .035, next - .061), ice * .75f);
                }
            }
            a = b;
        }
    }
}

// Simple piste signs, readable from the side camera even without a UI overlay.
void sign(MeshData& mesh, const HillProfile& p, double x, bool hs) {
    const auto at = ground(p, x).sample(x);
    const float pixel = .32f;
    const V foot = pt(at, 0., at.width * .5 + .9);
    board(mesh, foot, hs ? "HS" : "K", hs ? blue : red, pixel);
}

// Thin painted ribbon that follows the width of the landing or outrun.
void snow_line(MeshData& mesh, const HermiteSpline& spline, int side, double inset,
               float half_width, V color) {
    const auto row = [&](double x) {
        const auto point = spline.sample(x);
        const double z = side * (point.width * .5 - inset);
        return std::array<V, 2>{V{static_cast<float>(point.x), static_cast<float>(point.y) + .02f,
                                 static_cast<float>(z - half_width)},
                                V{static_cast<float>(point.x), static_cast<float>(point.y) + .02f,
                                 static_cast<float>(z + half_width)}};
    };
    const double end = spline.max_x();
    double x = spline.min_x();
    auto previous = row(x);
    while (x < end) {
        const double next = std::min(x + 1., end);
        const auto current = row(next);
        face(mesh, previous[0], previous[1], current[1], current[0], color);
        previous = current;
        x = next;
    }
}

// Wooden boards with steel posts that run along both edges of the course.
void bandy(MeshData& mesh, const HermiteSpline& spline, int side) {
    constexpr double offset = .30, bottom = -.45, top = .95;
    const double end = spline.max_x();
    const auto station = [&](double x) {
        const auto point = spline.sample(x);
        return V{static_cast<float>(point.x), static_cast<float>(point.y),
                 static_cast<float>(side * (point.width * .5 + offset))};
    };
    double x = spline.min_x();
    auto previous = station(x);
    while (x < end) {
        const double next = std::min(x + 1., end);
        const auto current = station(next);
        const V a0 = previous + V(0, static_cast<float>(bottom), 0);
        const V a1 = previous + V(0, static_cast<float>(top), 0);
        const V b0 = current + V(0, static_cast<float>(bottom), 0);
        const V b1 = current + V(0, static_cast<float>(top), 0);
        if (side > 0)
            face(mesh, b0, a0, a1, b1, timber);
        else
            face(mesh, a0, b0, b1, a1, timber);
        face(mesh, a1, b1, b1 + V(0, 0, .10f), a1 + V(0, 0, .10f), steel);
        previous = current;
        x = next;
    }
    for (double px = spline.min_x(); px <= end; px += 3.) {
        const auto at = station(px);
        box(mesh, at + V(0, static_cast<float>((bottom + top) * .5), 0),
            {.10f, static_cast<float>(top - bottom), .10f}, steel);
    }
}

// Rounded apron that closes the outrun instead of a straight cut.
void rounded_end(MeshData& mesh, const HillProfile& p) {
    const auto& outrun = p.outrun();
    const auto end = outrun.sample(outrun.max_x());
    const double radius = end.width * .5 + 14.; // cover the full outrun apron
    const V centre{static_cast<float>(outrun.max_x()), static_cast<float>(end.y) + .02f, 0.f};
    const auto rim = [&](int i, int segments) {
        const double angle = 3.14159265358979 * double(i) / segments;
        return V{static_cast<float>(outrun.max_x() + radius * std::sin(angle)),
                 static_cast<float>(end.y) + .02f,
                 static_cast<float>(-radius * std::cos(angle))};
    };
    constexpr int segments = 40;
    constexpr float drop = 2.5f;
    for (int i = 0; i < segments; ++i) {
        const V a = rim(i, segments), b = rim(i + 1, segments);
        tri(mesh, centre, b, a, snow);
        const V low_a = a - V(0, drop, 0), low_b = b - V(0, drop, 0);
        face(mesh, a, b, low_b, low_a, rock);
    }
}

void tower(MeshData& m, V base, float height) {
    for (float x : {-1.4f, 1.4f})
        for (float z : {-1.f, 1.f})
            box(m, base + V(x, 0, z), {.26, height, .26}, steel);
    for (float y = 2; y < height; y += 2.5f)
        box(m, base + V(0, y, 0), {3, .16, 2.2}, timber);
    box(m, base + V(0, height, 0), {4, 2.3, 3}, timber);
    box(m, base + V(0, height + .75, 1.52), {3.5, .95, .08}, ice);
    box(m, base + V(0, height + 2.3, 0), {4.5, .35, 3.5}, snow);
}

void markings(render::SceneData& scene, const HillProfile& profile, const HillLineManager& lines) {
    auto items = lines.render_all();
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& descriptor = lines.descriptors()[i];
        if (profile.has_distance_calibration() && items[i].placement == HillLinePlacement::Ok) {
            const auto owner = descriptor.owner;
            if (owner == HillLineOwner::ConstructionPoint || owner == HillLineOwner::HillSize) {
                sign(scene.terrain, profile, *items[i].resolved_x, owner == HillLineOwner::HillSize);
            } else if (owner == HillLineOwner::Distance && descriptor.distance_meters) {
                const int meters = static_cast<int>(*descriptor.distance_meters + .5);
                if (meters % 10 == 0 && meters > 0) {
                    const auto at = ground(profile, *items[i].resolved_x).sample(*items[i].resolved_x);
                    const V foot = pt(at, .15, -(at.width * .5 + .30));
                    board(scene.terrain, foot, std::to_string(meters), blue, .17f);
                }
            }
        }
        scene.markings.push_back(std::move(items[i].mesh));
    }
}

} // namespace

render::SceneData build_hill_scene(const sim::hill::HillDefinition& def, const sim::hill::HillProfile& p,
                                   std::uint32_t seed) {
    const HillLineManager lines(def, p);
    return build_hill_scene(def, p, lines, seed);
}

render::SceneData build_hill_scene(const sim::hill::HillDefinition& def, const sim::hill::HillProfile& p,
                                   const HillLineManager& lines, std::uint32_t seed) {
    render::SceneData scene;
    auto& mesh = scene.terrain;
    mesh = tessellate(p);
    for (auto& vertex : mesh.vertices) {
        vertex.color = vertex.position.x < 0 ? ice : snow;
        vertex.packed_snow = 1.f;
    }
    longitudinal(mesh, p.inrun(), true);
    longitudinal(mesh, p.landing(), false);
    longitudinal(mesh, p.outrun(), false);
    rounded_end(mesh, p);
    for (const int side : {-1, 1}) {
        snow_line(mesh, p.landing(), side, .9, .12f, safety);
        snow_line(mesh, p.outrun(), side, .9, .12f, safety);
        bandy(mesh, p.landing(), side);
        bandy(mesh, p.outrun(), side);
    }
    markings(scene, p, lines);
    inrun_furniture(mesh, p, def);
    start_banner(mesh, p, def);
    const auto& in = p.inrun();
    const double base = p.landing().knots().front().y - 1.;
    // Snow and exposed rock below the elevated inrun carry the steel supports.
    const auto foothill = [&](double x) { return std::lerp(base, in.sample(x).y, .40) - .25; };
    for (double x = in.min_x(); x < in.max_x(); x += 2.) {
        double next = std::min(x + 2., in.max_x());
        const double y = foothill(x), ny = foothill(next);
        face(mesh, {x, y, -11}, {x, y, 11}, {next, ny, 11}, {next, ny, -11}, snow * .84f);
        face(mesh, {x, y, 11}, {x, y - 4, 10}, {next, ny - 4, 10}, {next, ny, 11}, rock);
        face(mesh, {x, y, -11}, {next, ny, -11}, {next, ny - 4, -10}, {x, y - 4, -10}, rock);
        if (x == in.min_x())
            face(mesh, {x, y, -11}, {x, y - 4, -10}, {x, y - 4, 10}, {x, y, 11}, rock);
    }
    for (double x = in.min_x(); x < in.max_x(); x += 5.) {
        const auto at = in.sample(x);
        const double h = at.y - foothill(x);
        if (h > 0)
            for (int side : {-1, 1})
                box(mesh, {x, foothill(x), side * at.width * .42}, {.48, h, .48}, steel);
    }
    const auto& landing = p.landing();
    // Safety net, with upright posts and crossed strands on the far side.
    for (double x = landing.min_x(); x < landing.max_x(); x += 3.) {
        auto a = landing.sample(x), b = landing.sample(std::min(x + 3., landing.max_x()));
        double za = -a.width * .5 - .5, zb = -b.width * .5 - .5;
        box(mesh, pt(a, -.3, za), {.13, 1.9, .13}, steel);
        for (double y : {.2, .65, 1.1}) {
            face(mesh, pt(a, y, za), pt(b, y + .4, zb), pt(b, y + .48, zb), pt(a, y + .08, za), red);
            face(mesh, pt(a, y + .4, za), pt(b, y, zb), pt(b, y + .08, zb), pt(a, y + .48, za), red);
        }
    }
    auto at = landing.sample(std::lerp(landing.min_x(), landing.max_x(), .41));
    tower(mesh, pt(at, -.3, -at.width * .5 - 4), 5);
    const auto stand = p.outrun().sample(std::midpoint(p.outrun().min_x(), p.outrun().max_x()));
    for (int row = 0; row < 6; ++row) {
        V foot = pt(stand, -.6, -stand.width * .5 - 2. - row * 1.3);
        float h = .65f + row * .65f;
        box(mesh, foot, {12, h, 1.35}, steel);
        box(mesh, foot + V(0, h, 0), {12, .22, 1.36}, timber);
    }
    scene.materials = {
        {{1.f, 1.f, 1.f, 1.f}, {0.f, 0.f, .5f, .5f}},
        {{.93f, .98f, 1.f, 1.f}, {.5f, 0.f, .5f, .5f}},
        {{1.f, .97f, .90f, 1.f}, {0.f, .5f, .5f, .5f}},
        {{.90f, 1.f, .93f, 1.f}, {.5f, .5f, .5f, .5f}},
    };
    render::InstanceBatch trees;
    const bool reference = def.environment && !def.environment->heightmap.empty();
    if (reference) trees.mesh = make_spruce(false);
    else tree(trees.mesh, V(0), 1.f);
    const auto environment = make_environment_layout(p);
    for (const auto& placement : scatter_environment_trees(p, environment, seed)) {
        const auto transform = glm::scale(glm::translate(glm::mat4(1.f), V(placement.base)),
                                          V(static_cast<float>(placement.height)));
        trees.instances.push_back({transform, placement.material});
    }
    scene.instance_batches.push_back(std::move(trees));
    if (reference) add_landscape(scene, p, def.environment->heightmap, seed);
    return scene;
}
} // namespace ski::scene
