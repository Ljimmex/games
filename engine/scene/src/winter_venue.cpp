#include "winter_venue.hpp"
#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/glm_element_traits.hpp>
#include <limits>
#include <stdexcept>

namespace ski::scene {

void add_winter_venue(sim::hill::MeshData& mesh, const std::filesystem::path& path) {
    using namespace fastgltf;
    Parser parser;
    auto buffer = GltfDataBuffer::FromPath(path);
    if (buffer.error() != Error::None) throw std::runtime_error("Cannot open winter venue: " + path.string());
    auto parsed = parser.loadGltfBinary(buffer.get(), path.parent_path());
    if (parsed.error() != Error::None || validate(parsed.get()) != Error::None)
        throw std::runtime_error("Invalid winter venue: " + path.string());
    const auto& asset = parsed.get();
    // Importer bakes node transforms, normals and colours into one indexed world-space primitive.
    const auto& primitive = asset.meshes.at(0).primitives.at(0);
    if (primitive.type != PrimitiveType::Triangles || !primitive.indicesAccessor)
        throw std::runtime_error("Expected indexed winter venue triangles");
    auto attribute = [&](const char* name) -> const Accessor& {
        auto it = primitive.findAttribute(name);
        if (it == primitive.attributes.end()) throw std::runtime_error(std::string("Missing venue attribute ") + name);
        return asset.accessors.at(it->accessorIndex);
    };
    const auto& positions = attribute("POSITION");
    const auto& normals = attribute("NORMAL");
    const auto& colors = attribute("COLOR_0");
    const auto& indices = asset.accessors.at(*primitive.indicesAccessor);
    const auto base = mesh.vertices.size();
    if (positions.count != normals.count || positions.count != colors.count ||
        positions.count > UINT32_MAX - base || indices.count > UINT32_MAX - mesh.indices.size())
        throw std::runtime_error("Invalid winter venue geometry");
    mesh.vertices.resize(base + positions.count);
    iterateAccessorWithIndex<glm::vec3>(asset, positions, [&](auto value, auto i) { mesh.vertices[base+i].position = value; });
    iterateAccessorWithIndex<glm::vec3>(asset, normals, [&](auto value, auto i) { mesh.vertices[base+i].normal = value; });
    iterateAccessorWithIndex<glm::vec3>(asset, colors, [&](auto value, auto i) { mesh.vertices[base+i].color = value; });
    mesh.indices.reserve(mesh.indices.size() + indices.count);
    iterateAccessor<std::uint32_t>(asset, indices, [&](std::uint32_t index) {
        if (index >= positions.count) throw std::runtime_error("Winter venue index out of range");
        mesh.indices.push_back(static_cast<std::uint32_t>(base) + index);
    });
}
} // namespace ski::scene
