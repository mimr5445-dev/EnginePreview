#pragma once

#include "Engine/Geometry/Mesh.h"

#include <cstdint>

namespace EnginePreview::EngineCore::Geometry {

// Generates indexed, unit-sized primitives. Default meshes are cached and
// returned as shared immutable resources; non-default tessellation is created
// once per call and can likewise be shared by scene objects.
class PrimitiveGenerator final {
public:
    static MeshPtr Cube();
    static MeshPtr Sphere(std::uint32_t slices = 24, std::uint32_t stacks = 16);
    static MeshPtr Plane();
    static MeshPtr Cylinder(std::uint32_t slices = 24);
};

}  // namespace EnginePreview::EngineCore::Geometry
