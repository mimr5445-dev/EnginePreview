#include "Engine/Geometry/Mesh.h"

#include <atomic>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace EnginePreview::EngineCore::Geometry {
namespace {

std::atomic<MeshId> g_nextMeshId{1};

}  // namespace

Mesh::Mesh(std::vector<Vertex> vertices, std::vector<std::uint32_t> indices)
    : id_(g_nextMeshId.fetch_add(1, std::memory_order_relaxed)),
      vertices_(std::move(vertices)),
      indices_(std::move(indices)) {
    if (vertices_.empty() || indices_.empty() || indices_.size() % 3 != 0) {
        throw std::invalid_argument("A mesh requires vertices and triangle-list indices.");
    }
    if (vertices_.size() - 1 > std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument("A mesh exceeds the range of its 32-bit triangle indices.");
    }
    for (const Vertex& vertex : vertices_) {
        const Math::Vector3& position = vertex.position;
        const Math::Vector3& normal = vertex.normal;
        const float normalLengthSquared = normal.LengthSquared();
        if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z) ||
            !std::isfinite(normal.x) || !std::isfinite(normal.y) || !std::isfinite(normal.z) ||
            !std::isfinite(normalLengthSquared) || normalLengthSquared <= 1.0e-12f ||
            !std::isfinite(vertex.uv.x) || !std::isfinite(vertex.uv.y)) {
            throw std::invalid_argument("A mesh vertex contains non-finite data or a zero normal.");
        }
    }
    for (const std::uint32_t index : indices_) {
        if (index >= vertices_.size()) {
            throw std::invalid_argument("A mesh index refers to a vertex outside the mesh.");
        }
    }
    CalculateBounds();
}

void Mesh::CalculateBounds() noexcept {
    if (vertices_.empty()) {
        bounds_ = {};
        return;
    }
    bounds_.minimum = vertices_.front().position;
    bounds_.maximum = vertices_.front().position;
    for (const Vertex& vertex : vertices_) {
        bounds_.minimum.x = vertex.position.x < bounds_.minimum.x ? vertex.position.x : bounds_.minimum.x;
        bounds_.minimum.y = vertex.position.y < bounds_.minimum.y ? vertex.position.y : bounds_.minimum.y;
        bounds_.minimum.z = vertex.position.z < bounds_.minimum.z ? vertex.position.z : bounds_.minimum.z;
        bounds_.maximum.x = vertex.position.x > bounds_.maximum.x ? vertex.position.x : bounds_.maximum.x;
        bounds_.maximum.y = vertex.position.y > bounds_.maximum.y ? vertex.position.y : bounds_.maximum.y;
        bounds_.maximum.z = vertex.position.z > bounds_.maximum.z ? vertex.position.z : bounds_.maximum.z;
    }
    bounds_.valid = true;
}

}  // namespace EnginePreview::EngineCore::Geometry
