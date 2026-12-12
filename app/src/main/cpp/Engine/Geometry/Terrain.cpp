#include "Engine/Geometry/Terrain.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace EnginePreview::EngineCore::Geometry {
namespace {

constexpr std::uint32_t kMaximumHeightmapDimension = 4096u;
constexpr std::uint32_t kMaximumTerrainResolution = 128u;

float SmoothStep(float value) noexcept {
    value = std::clamp(value, 0.0f, 1.0f);
    return value * value * (3.0f - 2.0f * value);
}

float HashGrid(std::int32_t x, std::int32_t y, std::uint32_t seed) noexcept {
    std::uint32_t value = static_cast<std::uint32_t>(x) * 0x8da6b343u ^
                          static_cast<std::uint32_t>(y) * 0xd8163841u ^ seed;
    value ^= value >> 16u;
    value *= 0x7feb352du;
    value ^= value >> 15u;
    value *= 0x846ca68bu;
    value ^= value >> 16u;
    return static_cast<float>(value & 0x00ffffffu) / 16777215.0f;
}

float ValueNoise(float x, float y, std::uint32_t seed) noexcept {
    const auto x0 = static_cast<std::int32_t>(std::floor(x));
    const auto y0 = static_cast<std::int32_t>(std::floor(y));
    const float tx = SmoothStep(x - static_cast<float>(x0));
    const float ty = SmoothStep(y - static_cast<float>(y0));
    const float lower = HashGrid(x0, y0, seed) +
        (HashGrid(x0 + 1, y0, seed) - HashGrid(x0, y0, seed)) * tx;
    const float upper = HashGrid(x0, y0 + 1, seed) +
        (HashGrid(x0 + 1, y0 + 1, seed) - HashGrid(x0, y0 + 1, seed)) * tx;
    return lower + (upper - lower) * ty;
}

float FractalNoise(float x, float y, std::uint32_t seed) noexcept {
    float amplitude = 0.5f;
    float total = 0.0f;
    float weight = 0.0f;
    for (std::uint32_t octave = 0; octave < 5u; ++octave) {
        total += ValueNoise(x, y, seed + octave * 1013u) * amplitude;
        weight += amplitude;
        x *= 2.03f;
        y *= 2.03f;
        amplitude *= 0.5f;
    }
    return weight > 0.0f ? total / weight : 0.5f;
}

std::uint32_t WrapLatticeCoordinate(std::int32_t coordinate,
                                    std::uint32_t period) noexcept {
    const auto signedPeriod = static_cast<std::int32_t>(period);
    return static_cast<std::uint32_t>((coordinate % signedPeriod + signedPeriod) % signedPeriod);
}

float PeriodicValueNoise(float u, float v,
                         std::uint32_t periodX, std::uint32_t periodY,
                         std::uint32_t seed) noexcept {
    const float x = std::clamp(u, 0.0f, 1.0f) * static_cast<float>(periodX);
    const float y = std::clamp(v, 0.0f, 1.0f) * static_cast<float>(periodY);
    const auto rawX0 = static_cast<std::int32_t>(std::floor(x));
    const auto rawY0 = static_cast<std::int32_t>(std::floor(y));
    const auto x0 = WrapLatticeCoordinate(rawX0, periodX);
    const auto x1 = WrapLatticeCoordinate(rawX0 + 1, periodX);
    const auto y0 = WrapLatticeCoordinate(rawY0, periodY);
    const auto y1 = WrapLatticeCoordinate(rawY0 + 1, periodY);
    const float tx = SmoothStep(x - static_cast<float>(rawX0));
    const float ty = SmoothStep(y - static_cast<float>(rawY0));
    const float lower = HashGrid(static_cast<std::int32_t>(x0), static_cast<std::int32_t>(y0), seed) +
        (HashGrid(static_cast<std::int32_t>(x1), static_cast<std::int32_t>(y0), seed) -
         HashGrid(static_cast<std::int32_t>(x0), static_cast<std::int32_t>(y0), seed)) * tx;
    const float upper = HashGrid(static_cast<std::int32_t>(x0), static_cast<std::int32_t>(y1), seed) +
        (HashGrid(static_cast<std::int32_t>(x1), static_cast<std::int32_t>(y1), seed) -
         HashGrid(static_cast<std::int32_t>(x0), static_cast<std::int32_t>(y1), seed)) * tx;
    return lower + (upper - lower) * ty;
}

float PeriodicFractalNoise(float u, float v, std::uint32_t seed) noexcept {
    constexpr std::array<std::uint32_t, 5> periods{2u, 4u, 8u, 16u, 32u};
    float amplitude = 0.5f;
    float total = 0.0f;
    float weight = 0.0f;
    for (std::uint32_t octave = 0; octave < periods.size(); ++octave) {
        total += PeriodicValueNoise(u, v, periods[octave], periods[octave],
                                    seed + octave * 1013u) * amplitude;
        weight += amplitude;
        amplitude *= 0.5f;
    }
    return weight > 0.0f ? total / weight : 0.5f;
}

std::uint8_t ToByte(float value) noexcept {
    return static_cast<std::uint8_t>(std::clamp(value, 0.0f, 255.0f) + 0.5f);
}

}  // namespace

TerrainHeightmap::TerrainHeightmap(std::uint32_t width,
                                   std::uint32_t height,
                                   std::vector<float> heights)
    : width_(width), height_(height), heights_(std::move(heights)) {
    if (width_ < 2u || height_ < 2u ||
        width_ > kMaximumHeightmapDimension || height_ > kMaximumHeightmapDimension ||
        static_cast<std::uint64_t>(width_) * height_ != heights_.size()) {
        throw std::invalid_argument("Heightmap dimensions and samples are invalid.");
    }
    for (float& value : heights_) {
        if (!std::isfinite(value)) {
            throw std::invalid_argument("Heightmap samples must be finite normalized values.");
        }
        value = std::clamp(value, 0.0f, 1.0f);
    }
}

TerrainHeightmap TerrainHeightmap::GenerateProcedural(std::uint32_t width,
                                                       std::uint32_t height,
                                                       std::uint32_t seed) {
    if (width < 2u || height < 2u ||
        width > kMaximumHeightmapDimension || height > kMaximumHeightmapDimension) {
        throw std::invalid_argument("Procedural heightmap dimensions are outside the supported range.");
    }
    std::vector<float> heights(static_cast<std::size_t>(width) * height);
    for (std::uint32_t y = 0; y < height; ++y) {
        const float v = static_cast<float>(y) / static_cast<float>(height - 1u);
        for (std::uint32_t x = 0; x < width; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(width - 1u);
            const float broad = FractalNoise(u * 5.0f + 3.0f, v * 5.0f - 2.0f, seed);
            const float ridgeNoise = ValueNoise(u * 9.0f + 11.0f, v * 9.0f + 7.0f,
                                                seed ^ 0xa511e9b3u);
            const float ridges = 1.0f - std::abs(2.0f * ridgeNoise - 1.0f);
            const float detail = FractalNoise(u * 15.0f - 5.0f, v * 15.0f + 13.0f,
                                              seed ^ 0x63d83595u);
            const float valley = ValueNoise(u * 3.0f + 19.0f, v * 3.0f - 17.0f,
                                            seed ^ 0xc2b2ae35u);
            const float elevation = 0.06f + broad * 0.50f + ridges * 0.30f +
                                    detail * 0.18f - valley * 0.14f;
            heights[static_cast<std::size_t>(y) * width + x] =
                std::clamp(elevation, 0.0f, 1.0f);
        }
    }
    return TerrainHeightmap(width, height, std::move(heights));
}

float TerrainHeightmap::Sample(float u, float v) const noexcept {
    if (width_ < 2u || height_ < 2u || heights_.empty() || !std::isfinite(u) || !std::isfinite(v)) {
        return 0.5f;
    }
    const float x = std::clamp(u, 0.0f, 1.0f) * static_cast<float>(width_ - 1u);
    const float y = std::clamp(v, 0.0f, 1.0f) * static_cast<float>(height_ - 1u);
    const auto x0 = static_cast<std::uint32_t>(x);
    const auto y0 = static_cast<std::uint32_t>(y);
    const std::uint32_t x1 = std::min(x0 + 1u, width_ - 1u);
    const std::uint32_t y1 = std::min(y0 + 1u, height_ - 1u);
    const float tx = x - static_cast<float>(x0);
    const float ty = y - static_cast<float>(y0);
    const float topLeft = heights_[static_cast<std::size_t>(y0) * width_ + x0];
    const float topRight = heights_[static_cast<std::size_t>(y0) * width_ + x1];
    const float bottomLeft = heights_[static_cast<std::size_t>(y1) * width_ + x0];
    const float bottomRight = heights_[static_cast<std::size_t>(y1) * width_ + x1];
    const float top = topLeft + (topRight - topLeft) * tx;
    const float bottom = bottomLeft + (bottomRight - bottomLeft) * tx;
    return top + (bottom - top) * ty;
}

MeshPtr TerrainMeshGenerator::GenerateTile(const TerrainHeightmap& heightmap,
                                           const TerrainTileConfig& config) {
    if (!std::isfinite(config.width) || !std::isfinite(config.depth) ||
        !std::isfinite(config.elevationScale) || !std::isfinite(config.elevationOffset) ||
        !std::isfinite(config.textureRepeat) || config.width <= 0.0f || config.depth <= 0.0f ||
        config.elevationScale < 0.0f || config.textureRepeat <= 0.0f ||
        config.tilesAcross == 0u || config.tilesDeep == 0u ||
        config.tileX >= config.tilesAcross || config.tileZ >= config.tilesDeep) {
        throw std::invalid_argument("Terrain tile configuration is invalid.");
    }
    const std::uint32_t cells = std::clamp(config.cellsPerEdge, 2u, kMaximumTerrainResolution);
    const std::size_t rowSize = static_cast<std::size_t>(cells) + 1u;
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    vertices.reserve(rowSize * rowSize);
    indices.reserve(static_cast<std::size_t>(cells) * cells * 6u);

    const float tileU0 = static_cast<float>(config.tileX) / static_cast<float>(config.tilesAcross);
    const float tileU1 = static_cast<float>(config.tileX + 1u) / static_cast<float>(config.tilesAcross);
    const float tileV0 = static_cast<float>(config.tileZ) / static_cast<float>(config.tilesDeep);
    const float tileV1 = static_cast<float>(config.tileZ + 1u) / static_cast<float>(config.tilesDeep);
    const float du = (tileU1 - tileU0) / static_cast<float>(cells);
    const float dv = (tileV1 - tileV0) / static_cast<float>(cells);

    for (std::uint32_t row = 0; row <= cells; ++row) {
        const float localV = static_cast<float>(row) / static_cast<float>(cells);
        const float globalV = tileV0 + (tileV1 - tileV0) * localV;
        for (std::uint32_t column = 0; column <= cells; ++column) {
            const float localU = static_cast<float>(column) / static_cast<float>(cells);
            const float globalU = tileU0 + (tileU1 - tileU0) * localU;
            const float height = heightmap.Sample(globalU, globalV);
            // Sample across tile boundaries so adjacent tiles compute matching
            // edge normals instead of producing a lighting seam.
            const float leftU = std::max(0.0f, globalU - du);
            const float rightU = std::min(1.0f, globalU + du);
            const float backV = std::max(0.0f, globalV - dv);
            const float frontV = std::min(1.0f, globalV + dv);
            const float heightLeft = heightmap.Sample(leftU, globalV);
            const float heightRight = heightmap.Sample(rightU, globalV);
            const float heightBack = heightmap.Sample(globalU, backV);
            const float heightFront = heightmap.Sample(globalU, frontV);
            const float spanU = std::max(rightU - leftU, std::numeric_limits<float>::epsilon());
            const float spanV = std::max(frontV - backV, std::numeric_limits<float>::epsilon());
            const float worldSpanX = spanU * config.width *
                                     static_cast<float>(config.tilesAcross);
            const float worldSpanZ = spanV * config.depth *
                                     static_cast<float>(config.tilesDeep);
            const float slopeX = (heightRight - heightLeft) * config.elevationScale / worldSpanX;
            const float slopeZ = (heightFront - heightBack) * config.elevationScale / worldSpanZ;
            const Math::Vector3 normal{-slopeX, 1.0f, -slopeZ};
            const Math::Vector3 normalizedNormal = normal.Normalized();
            const float x = (localU - 0.5f) * config.width;
            const float z = (localV - 0.5f) * config.depth;
            const float y = (height - 0.5f) * config.elevationScale + config.elevationOffset;
            vertices.push_back({{x, y, z}, normalizedNormal,
                                {localU * config.textureRepeat, localV * config.textureRepeat}});
        }
    }

    for (std::uint32_t row = 0; row < cells; ++row) {
        for (std::uint32_t column = 0; column < cells; ++column) {
            const std::uint32_t topLeft = row * (cells + 1u) + column;
            const std::uint32_t topRight = topLeft + 1u;
            const std::uint32_t bottomLeft = topLeft + cells + 1u;
            const std::uint32_t bottomRight = bottomLeft + 1u;
            indices.insert(indices.end(), {
                topLeft, bottomLeft, topRight,
                topRight, bottomLeft, bottomRight,
            });
        }
    }
    return std::make_shared<Mesh>(std::move(vertices), std::move(indices));
}

std::array<MeshPtr, 3> TerrainMeshGenerator::GenerateLodMeshes(
    const TerrainHeightmap& heightmap,
    TerrainTileConfig config,
    const std::array<std::uint32_t, 3>& cellCounts) {
    std::array<MeshPtr, 3> meshes{};
    for (std::size_t index = 0; index < cellCounts.size(); ++index) {
        config.cellsPerEdge = cellCounts[index];
        meshes[index] = GenerateTile(heightmap, config);
    }
    return meshes;
}

std::uint32_t TerrainMeshGenerator::SelectLodLevel(
    float cameraDistance,
    const std::array<float, 2>& distanceThresholds) noexcept {
    if (!std::isfinite(cameraDistance)) {
        return static_cast<std::uint32_t>(distanceThresholds.size());
    }
    const float distance = std::max(cameraDistance, 0.0f);
    std::array<float, 2> thresholds = distanceThresholds;
    if (!std::isfinite(thresholds[0])) {
        thresholds[0] = 8.0f;
    }
    if (!std::isfinite(thresholds[1])) {
        thresholds[1] = 16.0f;
    }
    thresholds[0] = std::max(thresholds[0], 0.0f);
    thresholds[1] = std::max(thresholds[1], thresholds[0]);
    if (distance >= thresholds[1]) {
        return 2u;
    }
    if (distance >= thresholds[0]) {
        return 1u;
    }
    return 0u;
}

TexturePtr TerrainMeshGenerator::CreateProceduralTerrainTexture(std::uint32_t width,
                                                                 std::uint32_t height,
                                                                 std::uint32_t seed) {
    if (width < 2u || height < 2u || width > 512u || height > 512u) {
        throw std::invalid_argument("Procedural terrain texture dimensions are outside the mobile runtime limits.");
    }
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4u);
    for (std::uint32_t y = 0; y < height; ++y) {
        const float v = static_cast<float>(y) / static_cast<float>(height - 1u);
        for (std::uint32_t x = 0; x < width; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(width - 1u);
            const float broad = PeriodicFractalNoise(u, v, seed);
            const float detail = PeriodicValueNoise(u, v, 32u, 32u, seed ^ 0x9e3779b9u);
            const float rock = std::clamp((broad - 0.56f) * 4.0f + detail * 0.45f, 0.0f, 1.0f);
            const float grass = 1.0f - rock;
            const std::array<float, 3> color{
                49.0f + 96.0f * rock + 12.0f * detail,
                92.0f + 62.0f * grass + 18.0f * rock,
                41.0f + 24.0f * grass + 28.0f * rock,
            };
            const std::size_t offset = (static_cast<std::size_t>(y) * width + x) * 4u;
            pixels[offset + 0u] = ToByte(color[0]);
            pixels[offset + 1u] = ToByte(color[1]);
            pixels[offset + 2u] = ToByte(color[2]);
            pixels[offset + 3u] = 255u;
        }
    }
    return std::make_shared<Texture2D>(width, height, std::move(pixels), TextureColorSpace::SRGB);
}

}  // namespace EnginePreview::EngineCore::Geometry
