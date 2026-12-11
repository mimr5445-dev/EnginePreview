#pragma once

#include "Engine/Core/Math/Vector3.h"
#include "Engine/Geometry/Mesh.h"
#include "Engine/Geometry/Texture2D.h"

#include <cstdint>

namespace EnginePreview::EngineCore::Geometry {

struct LatitudeLongitude final {
    float latitudeDegrees = 0.0f;
    float longitudeDegrees = 0.0f;
};

// Equirectangular planet helpers. Latitude is north-positive in [-90, 90],
// longitude is east-positive in [-180, 180], and the prime meridian points +X.
class PlanetSurfaceGenerator final {
public:
    static Math::Vector3 DirectionFromLatitudeLongitude(float latitudeDegrees,
                                                        float longitudeDegrees) noexcept;
    static LatitudeLongitude LatitudeLongitudeFromDirection(
        const Math::Vector3& direction) noexcept;

    // Radius is in engine world units. Object transforms can apply additional
    // non-uniform or uniform scale without rebuilding the immutable mesh.
    static MeshPtr GenerateSphere(float radius = 1.0f,
                                  std::uint32_t slices = 48,
                                  std::uint32_t stacks = 24);

    // The Earth preview uses a deterministic, low-resolution RGBA8 map. It is
    // procedurally generated, so it has no third-party texture license.
    static TexturePtr CreateProceduralEarthTexture(std::uint32_t width = 256,
                                                    std::uint32_t height = 128,
                                                    std::uint32_t seed = 0x45415254u);
};

}  // namespace EnginePreview::EngineCore::Geometry
