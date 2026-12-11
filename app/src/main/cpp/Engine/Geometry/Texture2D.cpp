#include "Engine/Geometry/Texture2D.h"

#include <atomic>
#include <limits>
#include <stdexcept>
#include <utility>

namespace EnginePreview::EngineCore::Geometry {
namespace {

std::atomic<TextureId> g_nextTextureId{1};
constexpr std::uint32_t kMaximumTextureDimension = 4096;

}  // namespace

Texture2D::Texture2D(std::uint32_t width,
                     std::uint32_t height,
                     std::vector<std::uint8_t> rgbaPixels,
                     TextureColorSpace colorSpace)
    : id_(g_nextTextureId.fetch_add(1, std::memory_order_relaxed)),
      width_(width),
      height_(height),
      colorSpace_(colorSpace),
      rgbaPixels_(std::move(rgbaPixels)) {
    if (width_ == 0 || height_ == 0 ||
        width_ > kMaximumTextureDimension || height_ > kMaximumTextureDimension) {
        throw std::invalid_argument("Texture dimensions must be between 1 and 4096 pixels.");
    }
    const std::uint64_t expectedBytes = static_cast<std::uint64_t>(width_) * height_ * 4u;
    if (expectedBytes > std::numeric_limits<std::size_t>::max() ||
        rgbaPixels_.size() != static_cast<std::size_t>(expectedBytes)) {
        throw std::invalid_argument("RGBA8 texture storage does not match its dimensions.");
    }
}

}  // namespace EnginePreview::EngineCore::Geometry
