#include "Engine/VFX/ParticleTexture.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace EnginePreview::EngineCore::VFX {
namespace {

constexpr float kPi = 3.14159265358979323846f;

float Hash(std::uint32_t x, std::uint32_t y, std::uint32_t seed) noexcept {
    std::uint32_t value = x * 374761393u + y * 668265263u + seed * 1442695041u;
    value = (value ^ (value >> 13u)) * 1274126177u;
    value ^= value >> 16u;
    return static_cast<float>(value & 0x00ffffffu) / static_cast<float>(0x01000000u);
}

float Smooth(float value) noexcept {
    return value * value * (3.0f - 2.0f * value);
}

float ValueNoise(float x, float y, std::uint32_t seed) noexcept {
    const float floorX = std::floor(x);
    const float floorY = std::floor(y);
    const auto xi = static_cast<std::int32_t>(floorX);
    const auto yi = static_cast<std::int32_t>(floorY);
    const float tx = Smooth(x - floorX);
    const float ty = Smooth(y - floorY);
    const auto sample = [seed](std::int32_t sx, std::int32_t sy) {
        return Hash(static_cast<std::uint32_t>(sx) & 0xffffu,
                    static_cast<std::uint32_t>(sy) & 0xffffu, seed);
    };
    const float a = sample(xi, yi);
    const float b = sample(xi + 1, yi);
    const float c = sample(xi, yi + 1);
    const float d = sample(xi + 1, yi + 1);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
}

float FractalNoise(float x, float y, std::uint32_t seed) noexcept {
    float amplitude = 0.55f;
    float frequency = 1.0f;
    float total = 0.0f;
    float normalization = 0.0f;
    for (int octave = 0; octave < 4; ++octave) {
        total += ValueNoise(x * frequency, y * frequency,
                            seed + static_cast<std::uint32_t>(octave) * 17u) * amplitude;
        normalization += amplitude;
        amplitude *= 0.5f;
        frequency *= 2.03f;
    }
    return normalization > 0.0f ? total / normalization : 0.0f;
}

float Clamp01(float value) noexcept {
    return std::clamp(value, 0.0f, 1.0f);
}

struct TileSample final {
    float alpha = 0.0f;
    float brightness = 1.0f;
};

TileSample SampleTile(std::uint32_t tile, float u, float v) noexcept {
    const float x = u * 2.0f - 1.0f;
    const float y = v * 2.0f - 1.0f;
    const float radius = std::sqrt(x * x + y * y);
    const float angle = std::atan2(y, x);
    TileSample sample{};
    switch (tile) {
        case 0: {  // Soft additive/alpha circle.
            sample.alpha = Clamp01(1.0f - radius);
            sample.alpha *= sample.alpha;
            break;
        }
        case 1: {  // Dense smoke with eroded fractal edges.
            const float noise = FractalNoise(u * 4.5f + 0.3f, v * 4.5f - 0.2f, 7u);
            const float edge = 1.0f - Clamp01((radius - 0.42f - (noise - 0.5f) * 0.36f) * 2.4f);
            sample.alpha = Clamp01(edge) * (0.58f + 0.42f * noise);
            sample.brightness = 0.82f + 0.18f * noise;
            break;
        }
        case 2: {  // Flame teardrop.
            const float flameWidth = std::max(0.06f, (1.0f - v) * 0.72f);
            const float body = std::exp(-(x * x) / (flameWidth * flameWidth) * 1.8f);
            const float vertical = Clamp01(std::sin(v * kPi));
            const float noise = FractalNoise(u * 5.0f, v * 6.0f, 19u);
            sample.alpha = Clamp01(body * vertical * (0.65f + 0.55f * noise));
            sample.brightness = 0.9f + 0.1f * noise;
            break;
        }
        case 3: {  // Ground dust puff.
            const float noise = FractalNoise(u * 5.5f, v * 5.5f, 29u);
            const float cloud = 1.0f - Clamp01((radius - 0.5f - (noise - 0.5f) * 0.3f) * 2.2f);
            sample.alpha = Clamp01(cloud) * (0.45f + 0.55f * noise) * 0.85f;
            sample.brightness = 0.72f + 0.28f * noise;
            break;
        }
        case 4: {  // Narrow spark streak.
            const float streak = std::exp(-std::abs(x) * 9.0f) *
                                 std::exp(-std::abs(y) * 2.2f);
            sample.alpha = Clamp01(streak);
            sample.brightness = 1.0f;
            break;
        }
        case 5: {  // Broad fog bank.
            const float noise = FractalNoise(u * 3.0f + 1.7f, v * 3.0f, 43u);
            const float fog = 1.0f - Clamp01((radius - 0.32f - (noise - 0.5f) * 0.42f) * 1.8f);
            sample.alpha = Clamp01(fog) * (0.38f + 0.32f * noise);
            sample.brightness = 0.9f;
            break;
        }
        case 6: {  // Camera-facing flash with a subtle starburst.
            const float core = std::exp(-radius * radius * 5.5f);
            const float rays = 0.5f + 0.5f * std::cos(angle * 6.0f);
            sample.alpha = Clamp01(core + std::exp(-radius * 3.0f) * rays * 0.28f);
            sample.brightness = 1.0f;
            break;
        }
        case 7: {  // Expanding shockwave ring.
            const float ring = std::exp(-std::abs(radius - 0.58f) * 34.0f);
            const float inner = std::exp(-std::abs(radius - 0.42f) * 60.0f) * 0.2f;
            sample.alpha = Clamp01(ring + inner);
            sample.brightness = 1.0f;
            break;
        }
        default:
            break;
    }
    return sample;
}

std::uint8_t ToByte(float value) noexcept {
    return static_cast<std::uint8_t>(std::lround(Clamp01(value) * 255.0f));
}

}  // namespace

Geometry::TexturePtr ParticleTextureAtlas::Create() {
    constexpr std::uint32_t tile = kTileSize;
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kWidth) * kHeight * 4u, 0u);
    for (std::uint32_t tileIndex = 0; tileIndex < kTileCount; ++tileIndex) {
        for (std::uint32_t y = 0; y < tile; ++y) {
            for (std::uint32_t x = 0; x < tile; ++x) {
                const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(tile);
                const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(tile);
                const TileSample sample = SampleTile(tileIndex, u, v);
                const std::size_t pixel = (static_cast<std::size_t>(y) * kWidth +
                                           tileIndex * tile + x) * 4u;
                pixels[pixel + 0u] = ToByte(sample.brightness);
                pixels[pixel + 1u] = ToByte(sample.brightness);
                pixels[pixel + 2u] = ToByte(sample.brightness);
                pixels[pixel + 3u] = ToByte(sample.alpha);
            }
        }
    }
    return std::make_shared<Geometry::Texture2D>(kWidth, kHeight, std::move(pixels),
                                                 Geometry::TextureColorSpace::SRGB);
}

}  // namespace EnginePreview::EngineCore::VFX