#include "Engine/Geometry/PlanetSurface.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace EnginePreview::EngineCore::Geometry {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegreesPerRadian = 180.0f / kPi;
constexpr float kRadiansPerDegree = kPi / 180.0f;

struct LandMass final {
    float latitude;
    float longitude;
    float latitudeRadius;
    float longitudeRadius;
};

constexpr std::array<LandMass, 13> kContinents{{
    {48.0f, -108.0f, 31.0f, 42.0f},  // North America
    {-17.0f, -61.0f, 34.0f, 23.0f},  // South America
    {73.0f, -42.0f, 12.0f, 17.0f},   // Greenland
    {52.0f, 35.0f, 25.0f, 42.0f},    // Europe
    {48.0f, 92.0f, 30.0f, 58.0f},    // Asia
    {7.0f, 20.0f, 34.0f, 25.0f},     // Africa
    {24.0f, 47.0f, 15.0f, 20.0f},    // Arabia
    {19.0f, 78.0f, 15.0f, 17.0f},    // India
    {10.0f, 123.0f, 18.0f, 30.0f},   // Southeast Asia
    {-24.0f, 134.0f, 17.0f, 26.0f},  // Australia
    {37.0f, 139.0f, 8.0f, 9.0f},     // Japan
    {-20.0f, 47.0f, 12.0f, 6.0f},    // Madagascar
    {-79.0f, 0.0f, 11.0f, 175.0f},   // Antarctica
}};

float WrapLongitudeDelta(float degrees) noexcept {
    return std::remainder(degrees, 360.0f);
}

float CoastlineNoise(float latitudeDegrees, float longitudeDegrees,
                     std::uint32_t seed) noexcept {
    const float latitude = latitudeDegrees * kRadiansPerDegree;
    const float longitude = longitudeDegrees * kRadiansPerDegree;
    const float seedPhase = static_cast<float>(seed & 0xffffu) * 0.00031f;
    const float broad = std::sin(longitude * 3.0f + std::sin(latitude * 2.0f + seedPhase)) *
                        std::cos(latitude * 4.0f - longitude * 2.0f);
    const float detail = std::sin(longitude * 11.0f + latitude * 7.0f + seedPhase * 2.0f) *
                         std::cos(latitude * 13.0f - longitude * 5.0f);
    return 0.5f + broad * 0.18f + detail * 0.07f;
}

float LandCoverage(float latitudeDegrees, float longitudeDegrees) noexcept {
    float coverage = -2.0f;
    for (const LandMass& mass : kContinents) {
        const float latitudeDelta = latitudeDegrees - mass.latitude;
        const float longitudeDelta = WrapLongitudeDelta(longitudeDegrees - mass.longitude) *
            std::max(std::cos(mass.latitude * kRadiansPerDegree), 0.12f);
        const float normalizedLatitude = latitudeDelta / mass.latitudeRadius;
        const float normalizedLongitude = longitudeDelta / mass.longitudeRadius;
        const float ellipse = std::sqrt(normalizedLatitude * normalizedLatitude +
                                        normalizedLongitude * normalizedLongitude);
        coverage = std::max(coverage, 1.0f - ellipse);
    }
    return coverage;
}

std::uint8_t ToByte(float value) noexcept {
    return static_cast<std::uint8_t>(std::clamp(value, 0.0f, 255.0f) + 0.5f);
}

std::array<float, 3> Mix(const std::array<float, 3>& a,
                         const std::array<float, 3>& b,
                         float t) noexcept {
    t = std::clamp(t, 0.0f, 1.0f);
    return {a[0] + (b[0] - a[0]) * t,
            a[1] + (b[1] - a[1]) * t,
            a[2] + (b[2] - a[2]) * t};
}

}  // namespace

Math::Vector3 PlanetSurfaceGenerator::DirectionFromLatitudeLongitude(
    float latitudeDegrees, float longitudeDegrees) noexcept {
    if (!std::isfinite(latitudeDegrees) || !std::isfinite(longitudeDegrees)) {
        return {1.0f, 0.0f, 0.0f};
    }
    const float latitude = std::clamp(latitudeDegrees, -90.0f, 90.0f) * kRadiansPerDegree;
    const float longitude = std::remainder(longitudeDegrees, 360.0f) * kRadiansPerDegree;
    const float latitudeCosine = std::cos(latitude);
    return {latitudeCosine * std::cos(longitude),
            std::sin(latitude),
            latitudeCosine * std::sin(longitude)};
}

LatitudeLongitude PlanetSurfaceGenerator::LatitudeLongitudeFromDirection(
    const Math::Vector3& direction) noexcept {
    const float lengthSquared = direction.LengthSquared();
    if (!std::isfinite(direction.x) || !std::isfinite(direction.y) ||
        !std::isfinite(direction.z) || !std::isfinite(lengthSquared) ||
        lengthSquared <= 1.0e-12f) {
        return {};
    }
    const Math::Vector3 unit = direction / std::sqrt(lengthSquared);
    return {
        std::asin(std::clamp(unit.y, -1.0f, 1.0f)) * kDegreesPerRadian,
        std::atan2(unit.z, unit.x) * kDegreesPerRadian,
    };
}

MeshPtr PlanetSurfaceGenerator::GenerateSphere(float radius,
                                                std::uint32_t slices,
                                                std::uint32_t stacks) {
    if (!std::isfinite(radius) || radius <= 0.0f) {
        throw std::invalid_argument("Planet radius must be finite and greater than zero.");
    }
    slices = std::clamp(slices, 3u, 128u);
    stacks = std::clamp(stacks, 2u, 128u);
    const std::size_t rowSize = static_cast<std::size_t>(slices) + 1u;
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    vertices.reserve((static_cast<std::size_t>(stacks) + 1u) * rowSize);
    indices.reserve(static_cast<std::size_t>(stacks) * slices * 6u);

    for (std::uint32_t stack = 0; stack <= stacks; ++stack) {
        const float v = static_cast<float>(stack) / static_cast<float>(stacks);
        const float latitude = 90.0f - v * 180.0f;
        for (std::uint32_t slice = 0; slice <= slices; ++slice) {
            const float u = static_cast<float>(slice) / static_cast<float>(slices);
            const float longitude = u * 360.0f - 180.0f;
            const Math::Vector3 normal = DirectionFromLatitudeLongitude(latitude, longitude);
            vertices.push_back({normal * radius, normal, {u, v}});
        }
    }

    for (std::uint32_t stack = 0; stack < stacks; ++stack) {
        for (std::uint32_t slice = 0; slice < slices; ++slice) {
            const std::uint32_t first = stack * (slices + 1u) + slice;
            const std::uint32_t nextRow = first + slices + 1u;
            indices.insert(indices.end(), {
                first, first + 1u, nextRow,
                first + 1u, nextRow + 1u, nextRow,
            });
        }
    }
    return std::make_shared<Mesh>(std::move(vertices), std::move(indices));
}

TexturePtr PlanetSurfaceGenerator::CreateProceduralEarthTexture(std::uint32_t width,
                                                                 std::uint32_t height,
                                                                 std::uint32_t seed) {
    if (width < 8u || height < 4u || width > 1024u || height > 512u) {
        throw std::invalid_argument("Procedural Earth texture dimensions are outside the mobile preview limits.");
    }
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4u);
    constexpr std::array<float, 3> deepOcean{8.0f, 39.0f, 99.0f};
    constexpr std::array<float, 3> shallowOcean{22.0f, 117.0f, 157.0f};
    constexpr std::array<float, 3> lowland{52.0f, 131.0f, 69.0f};
    constexpr std::array<float, 3> highland{139.0f, 119.0f, 76.0f};
    constexpr std::array<float, 3> snow{224.0f, 228.0f, 223.0f};

    for (std::uint32_t y = 0; y < height; ++y) {
        const float v = static_cast<float>(y) / static_cast<float>(height - 1u);
        const float latitude = 90.0f - 180.0f * v;
        for (std::uint32_t x = 0; x < width; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(width - 1u);
            const float longitude = -180.0f + 360.0f * u;
            const float coverage = LandCoverage(latitude, longitude);
            const float noise = CoastlineNoise(latitude, longitude, seed);
            const float landSignal = coverage + (noise - 0.5f) * 0.52f;
            const float landMask = std::clamp((landSignal + 0.06f) / 0.12f, 0.0f, 1.0f);
            const float polar = std::clamp((std::abs(latitude) - 70.0f) / 15.0f, 0.0f, 1.0f);
            const float terrainHeight = std::clamp(coverage * 0.55f + noise * 0.65f, 0.0f, 1.0f);
            const auto landBase = terrainHeight > 0.78f
                ? Mix(highland, snow, std::clamp((terrainHeight - 0.78f) * 4.0f + polar * 0.8f, 0.0f, 1.0f))
                : Mix(lowland, highland, std::clamp((terrainHeight - 0.42f) * 1.6f, 0.0f, 1.0f));
            const float coast = std::clamp((landSignal + 0.26f) / 0.38f, 0.0f, 1.0f);
            const auto ocean = Mix(shallowOcean, deepOcean, coast);
            const auto color = Mix(ocean, landBase, landMask);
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
