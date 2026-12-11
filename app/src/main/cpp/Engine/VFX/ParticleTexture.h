#pragma once

#include "Engine/Geometry/Texture2D.h"

#include <cstdint>

namespace EnginePreview::EngineCore::VFX {

// Procedural 8-tile particle atlas generated in code. The same deterministic
// data feeds host tests and the Vulkan upload, so no external art assets or
// runtime shader/noise textures are required on device.
class ParticleTextureAtlas final {
public:
    static constexpr std::uint32_t kTileSize = 64;
    static constexpr std::uint32_t kTileCount = 8;
    static constexpr std::uint32_t kWidth = kTileSize * kTileCount;
    static constexpr std::uint32_t kHeight = kTileSize;

    static Geometry::TexturePtr Create();

    ParticleTextureAtlas() = delete;
};

}  // namespace EnginePreview::EngineCore::VFX