#include "ski_sim/hill/mesh_data.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace ski::sim::hill {
namespace {
void append_strip(MeshData& mesh, Surface surface, const HermiteSpline& spline,
                  double start, double end, double step) {
    auto& range = mesh.surfaces[static_cast<std::size_t>(surface)];
    range.first = static_cast<std::uint32_t>(mesh.indices.size());
    const auto append_row = [&](double x) {
        const auto p = spline.sample(x);
        const double length = std::hypot(1., p.slope);
        const glm::vec3 normal(-p.slope / length, 1. / length, 0);
        const glm::vec3 edge(p.x, p.y, p.width / 2);
        if (!std::isfinite(edge.x) || !std::isfinite(edge.y) || !std::isfinite(edge.z) || edge.z <= 0)
            throw std::invalid_argument("Hill cross-section exceeds mesh precision");
        mesh.vertices.push_back({{edge.x, edge.y, -edge.z}, normal, {0, edge.x}});
        mesh.vertices.push_back({edge, normal, {1, edge.x}});
    };
    append_row(start);
    double left = start;
    for (const auto& knot : spline.knots()) {
        const double right = std::min(knot.x, end);
        if (right <= left) continue;
        const double cells = std::ceil((right - left) / step);
        if (cells > (std::numeric_limits<std::uint32_t>::max() - mesh.indices.size()) / 6)
            throw std::length_error("Hill mesh exceeds the indexed draw limit");
        const auto count = static_cast<std::uint32_t>(cells);
        for (std::uint32_t i = 1; i <= count; ++i) {
            const auto a = static_cast<std::uint32_t>(mesh.vertices.size() - 2);
            append_row(std::lerp(left, right, double(i) / count));
            if (mesh.vertices[a + 2].position.x <= mesh.vertices[a].position.x)
                throw std::invalid_argument("Hill stations coincide at mesh precision");
            mesh.indices.insert(mesh.indices.end(), {a, a+1, a+2, a+2, a+1, a+3});
        }
        left = right;
        if (left == end) break;
    }
    range.count = static_cast<std::uint32_t>(mesh.indices.size()) - range.first;
}
} // namespace

MeshData tessellate(const HillProfile& profile, double step) {
    if (!(step >= 0.25 && step <= 1.0))
        throw std::invalid_argument("Hill mesh step must be between 0.25 and 1 metre");
    MeshData mesh;
    const auto& inrun = profile.inrun();
    const auto& knots = inrun.knots();
    // The last authored inrun span is the takeoff table. A two-knot inrun has
    // no distinct table start, so expose its final cross-section interval.
    const double table = knots.size() > 2 ? knots[knots.size()-2].x :
        std::max(inrun.min_x(), inrun.max_x() - step);
    append_strip(mesh, Surface::Inrun, inrun, inrun.min_x(), table, step);
    append_strip(mesh, Surface::Takeoff, inrun, table, inrun.max_x(), step);
    const auto& landing = profile.landing();
    const auto& outrun = profile.outrun();
    append_strip(mesh, Surface::Landing, landing, landing.min_x(), landing.max_x(), step);
    const auto seam = mesh.vertices.size();
    append_strip(mesh, Surface::Outrun, outrun, outrun.min_x(), outrun.max_x(), step);
    // HILL-01 permits a micrometre of authoring tolerance at this join.
    // Share the boundary coordinates exactly, keeping separate draw ranges.
    mesh.vertices[seam] = mesh.vertices[seam - 2];
    mesh.vertices[seam + 1] = mesh.vertices[seam - 1];
    return mesh;
}
} // namespace ski::sim::hill
