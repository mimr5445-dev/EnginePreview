#pragma once

#include "Engine/Core/Math/Vector2.h"
#include "Engine/Core/Math/Vector3.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace EnginePreview::EngineCore::Geometry {

using MeshId = std::uint64_t;

struct Vertex final {
    Math::Vector3 position{};
    Math::Vector3 normal{0.0f, 1.0f, 0.0f};
    Math::Vector2 uv{};
};
static_assert(sizeof(Vertex) == sizeof(float) * 8, "Vertex data must be tightly packed for Vulkan input attributes.");

struct BoundingBox final {
    Math::Vector3 minimum{};
    Math::Vector3 maximum{};
    bool valid = false;
};

// Immutable CPU mesh data. Scene objects share meshes through MeshPtr so
// generators and GPU upload caches can reuse a single resource across objects.
class Mesh final {
public:
    Mesh(std::vector<Vertex> vertices, std::vector<std::uint32_t> indices);

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;
    Mesh(Mesh&&) = delete;
    Mesh& operator=(Mesh&&) = delete;

    MeshId Id() const noexcept { return id_; }
    const std::vector<Vertex>& Vertices() const noexcept { return vertices_; }
    const std::vector<std::uint32_t>& Indices() const noexcept { return indices_; }
    const BoundingBox& Bounds() const noexcept { return bounds_; }
    bool IsValid() const noexcept { return bounds_.valid && !vertices_.empty() && !indices_.empty(); }

private:
    void CalculateBounds() noexcept;

    MeshId id_ = 0;
    std::vector<Vertex> vertices_;
    std::vector<std::uint32_t> indices_;
    BoundingBox bounds_{};
};

using MeshPtr = std::shared_ptr<const Mesh>;

}  // namespace EnginePreview::EngineCore::Geometry
