#pragma once

#include "Engine/Geometry/Mesh.h"
#include "Engine/Geometry/Texture2D.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace EnginePreview::EngineCore::Geometry {

// A compact normalized single-channel height field. Tile generation samples only
// a requested window, so callers can stream large worlds a small region at a time.
class TerrainHeightmap final {
public:
    TerrainHeightmap(std::uint32_t width,
                     std::uint32_t height,
                     std::vector<float> heights);

    static TerrainHeightmap GenerateProcedural(std::uint32_t width = 128,
                                               std::uint32_t height = 128,
                                               std::uint32_t seed = 0x54455252u);

    std::uint32_t Width() const noexcept { return width_; }
    std::uint32_t Height() const noexcept { return height_; }
    const std::vector<float>& Values() const noexcept { return heights_; }
    float Sample(float u, float v) const noexcept;

private:
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::vector<float> heights_;
};

struct TerrainTileConfig final {
    float width = 6.0f;
    float depth = 6.0f;
    float elevationScale = 1.8f;
    float elevationOffset = 0.0f;
    float textureRepeat = 4.0f;
    std::uint32_t cellsPerEdge = 48;
    std::uint32_t tileX = 1;
    std::uint32_t tileZ = 1;
    std::uint32_t tilesAcross = 4;
    std::uint32_t tilesDeep = 4;
};

class TerrainMeshGenerator final {
public:
    static MeshPtr GenerateTile(const TerrainHeightmap& heightmap,
                                const TerrainTileConfig& config);
    static std::array<MeshPtr, 3> GenerateLodMeshes(
        const TerrainHeightmap& heightmap,
        TerrainTileConfig config,
        const std::array<std::uint32_t, 3>& cellCounts = {48u, 24u, 12u});

    // Thresholds are ascending world-space camera distances. The returned level
    // increases monotonically as the camera moves away from the tile.
    static std::uint32_t SelectLodLevel(
        float cameraDistance,
        const std::array<float, 2>& distanceThresholds = {8.0f, 16.0f}) noexcept;

    static TexturePtr CreateProceduralTerrainTexture(std::uint32_t width = 64,
                                                      std::uint32_t height = 64,
                                                      std::uint32_t seed = 0x4d4f5353u);
};

}  // namespace EnginePreview::EngineCore::Geometry
