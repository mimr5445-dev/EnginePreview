#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace EnginePreview::EngineCore::Geometry {

using TextureId = std::uint64_t;

enum class TextureColorSpace : std::uint8_t {
    Linear,
    SRGB,
};

// Immutable, tightly packed RGBA8 texture data. Vulkan uploads each shared
// texture once and keeps the GPU image cached for its lifetime.
class Texture2D final {
public:
    Texture2D(std::uint32_t width,
              std::uint32_t height,
              std::vector<std::uint8_t> rgbaPixels,
              TextureColorSpace colorSpace = TextureColorSpace::Linear);

    Texture2D(const Texture2D&) = delete;
    Texture2D& operator=(const Texture2D&) = delete;
    Texture2D(Texture2D&&) = delete;
    Texture2D& operator=(Texture2D&&) = delete;

    TextureId Id() const noexcept { return id_; }
    std::uint32_t Width() const noexcept { return width_; }
    std::uint32_t Height() const noexcept { return height_; }
    TextureColorSpace ColorSpace() const noexcept { return colorSpace_; }
    const std::vector<std::uint8_t>& Pixels() const noexcept { return rgbaPixels_; }

private:
    TextureId id_ = 0;
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    TextureColorSpace colorSpace_ = TextureColorSpace::Linear;
    std::vector<std::uint8_t> rgbaPixels_;
};

using TexturePtr = std::shared_ptr<const Texture2D>;

}  // namespace EnginePreview::EngineCore::Geometry
