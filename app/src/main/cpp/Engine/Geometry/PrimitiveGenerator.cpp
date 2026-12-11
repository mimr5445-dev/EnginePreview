#include "Engine/Geometry/PrimitiveGenerator.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace EnginePreview::EngineCore::Geometry {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr std::uint32_t kDefaultSphereSlices = 24;
constexpr std::uint32_t kDefaultSphereStacks = 16;
constexpr std::uint32_t kDefaultCylinderSlices = 24;

void AddQuad(std::vector<Vertex>& vertices,
             std::vector<std::uint32_t>& indices,
             const std::array<Math::Vector3, 4>& positions,
             const Math::Vector3& normal) {
    const std::uint32_t first = static_cast<std::uint32_t>(vertices.size());
    constexpr std::array<Math::Vector2, 4> uvs{{
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f},
    }};
    for (std::size_t corner = 0; corner < positions.size(); ++corner) {
        vertices.push_back({positions[corner], normal, uvs[corner]});
    }
    indices.insert(indices.end(), {
        first, first + 1, first + 2,
        first, first + 2, first + 3,
    });
}

MeshPtr BuildCube() {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    vertices.reserve(24);
    indices.reserve(36);

    AddQuad(vertices, indices, {{{-0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f,  0.5f},
                                { 0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}}}, {0.0f, 0.0f, 1.0f});
    AddQuad(vertices, indices, {{{ 0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, -0.5f},
                                {-0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}}}, {0.0f, 0.0f, -1.0f});
    AddQuad(vertices, indices, {{{ 0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f, -0.5f},
                                { 0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f,  0.5f}}}, {1.0f, 0.0f, 0.0f});
    AddQuad(vertices, indices, {{{-0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f,  0.5f},
                                {-0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f, -0.5f}}}, {-1.0f, 0.0f, 0.0f});
    AddQuad(vertices, indices, {{{-0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f},
                                { 0.5f,  0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}}}, {0.0f, 1.0f, 0.0f});
    AddQuad(vertices, indices, {{{-0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f, -0.5f},
                                { 0.5f, -0.5f,  0.5f}, {-0.5f, -0.5f,  0.5f}}}, {0.0f, -1.0f, 0.0f});
    return std::make_shared<Mesh>(std::move(vertices), std::move(indices));
}

MeshPtr BuildSphere(std::uint32_t slices, std::uint32_t stacks) {
    slices = std::clamp(slices, 3u, 128u);
    stacks = std::clamp(stacks, 2u, 128u);
    const std::size_t rowSize = static_cast<std::size_t>(slices) + 1;
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    vertices.reserve((static_cast<std::size_t>(stacks) + 1) * rowSize);
    indices.reserve(static_cast<std::size_t>(stacks) * slices * 6);

    for (std::uint32_t stack = 0; stack <= stacks; ++stack) {
        const float v = static_cast<float>(stack) / static_cast<float>(stacks);
        const float theta = v * kPi;
        const float ringRadius = std::sin(theta);
        const float y = std::cos(theta);
        for (std::uint32_t slice = 0; slice <= slices; ++slice) {
            const float u = static_cast<float>(slice) / static_cast<float>(slices);
            const float phi = u * 2.0f * kPi;
            const Math::Vector3 normal{ringRadius * std::cos(phi), y, ringRadius * std::sin(phi)};
            vertices.push_back({0.5f * normal, normal, {u, 1.0f - v}});
        }
    }

    for (std::uint32_t stack = 0; stack < stacks; ++stack) {
        for (std::uint32_t slice = 0; slice < slices; ++slice) {
            const std::uint32_t first = stack * (slices + 1) + slice;
            const std::uint32_t nextRow = first + slices + 1;
            indices.insert(indices.end(), {
                first, first + 1, nextRow,
                first + 1, nextRow + 1, nextRow,
            });
        }
    }
    return std::make_shared<Mesh>(std::move(vertices), std::move(indices));
}

MeshPtr BuildPlane() {
    std::vector<Vertex> vertices{
        {{-0.5f, 0.0f, -0.5f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}},
        {{ 0.5f, 0.0f, -0.5f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}},
        {{ 0.5f, 0.0f,  0.5f}, {0.0f, 1.0f, 0.0f}, {1.0f, 1.0f}},
        {{-0.5f, 0.0f,  0.5f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f}},
    };
    std::vector<std::uint32_t> indices{0, 2, 1, 0, 3, 2};
    return std::make_shared<Mesh>(std::move(vertices), std::move(indices));
}

MeshPtr BuildCylinder(std::uint32_t slices) {
    slices = std::clamp(slices, 3u, 128u);
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    vertices.reserve(static_cast<std::size_t>(slices + 1) * 2 + static_cast<std::size_t>(slices + 2) * 2);
    indices.reserve(static_cast<std::size_t>(slices) * 12);

    for (std::uint32_t slice = 0; slice <= slices; ++slice) {
        const float u = static_cast<float>(slice) / static_cast<float>(slices);
        const float angle = u * 2.0f * kPi;
        const float x = std::cos(angle);
        const float z = std::sin(angle);
        const Math::Vector3 normal{x, 0.0f, z};
        vertices.push_back({{0.5f * x, -0.5f, 0.5f * z}, normal, {u, 1.0f}});
        vertices.push_back({{0.5f * x,  0.5f, 0.5f * z}, normal, {u, 0.0f}});
    }
    for (std::uint32_t slice = 0; slice < slices; ++slice) {
        const std::uint32_t lower = slice * 2;
        const std::uint32_t upper = lower + 1;
        const std::uint32_t nextLower = lower + 2;
        const std::uint32_t nextUpper = upper + 2;
        indices.insert(indices.end(), {
            lower, upper, nextLower,
            upper, nextUpper, nextLower,
        });
    }

    const std::uint32_t topCenter = static_cast<std::uint32_t>(vertices.size());
    vertices.push_back({{0.0f, 0.5f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.5f, 0.5f}});
    const std::uint32_t topRing = static_cast<std::uint32_t>(vertices.size());
    for (std::uint32_t slice = 0; slice <= slices; ++slice) {
        const float angle = (static_cast<float>(slice) / static_cast<float>(slices)) * 2.0f * kPi;
        const float x = std::cos(angle);
        const float z = std::sin(angle);
        vertices.push_back({{0.5f * x, 0.5f, 0.5f * z}, {0.0f, 1.0f, 0.0f}, {0.5f + 0.5f * x, 0.5f + 0.5f * z}});
    }
    const std::uint32_t bottomCenter = static_cast<std::uint32_t>(vertices.size());
    vertices.push_back({{0.0f, -0.5f, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.5f, 0.5f}});
    const std::uint32_t bottomRing = static_cast<std::uint32_t>(vertices.size());
    for (std::uint32_t slice = 0; slice <= slices; ++slice) {
        const float angle = (static_cast<float>(slice) / static_cast<float>(slices)) * 2.0f * kPi;
        const float x = std::cos(angle);
        const float z = std::sin(angle);
        vertices.push_back({{0.5f * x, -0.5f, 0.5f * z}, {0.0f, -1.0f, 0.0f}, {0.5f + 0.5f * x, 0.5f + 0.5f * z}});
    }
    for (std::uint32_t slice = 0; slice < slices; ++slice) {
        indices.insert(indices.end(), {
            topCenter, topRing + slice + 1, topRing + slice,
            bottomCenter, bottomRing + slice, bottomRing + slice + 1,
        });
    }
    return std::make_shared<Mesh>(std::move(vertices), std::move(indices));
}

}  // namespace

MeshPtr PrimitiveGenerator::Cube() {
    static const MeshPtr mesh = BuildCube();
    return mesh;
}

MeshPtr PrimitiveGenerator::Sphere(std::uint32_t slices, std::uint32_t stacks) {
    if (slices == kDefaultSphereSlices && stacks == kDefaultSphereStacks) {
        static const MeshPtr mesh = BuildSphere(kDefaultSphereSlices, kDefaultSphereStacks);
        return mesh;
    }
    return BuildSphere(slices, stacks);
}

MeshPtr PrimitiveGenerator::Plane() {
    static const MeshPtr mesh = BuildPlane();
    return mesh;
}

MeshPtr PrimitiveGenerator::Cylinder(std::uint32_t slices) {
    if (slices == kDefaultCylinderSlices) {
        static const MeshPtr mesh = BuildCylinder(kDefaultCylinderSlices);
        return mesh;
    }
    return BuildCylinder(slices);
}

}  // namespace EnginePreview::EngineCore::Geometry
