#pragma once

#include <algorithm>
#include <cstdint>

namespace EnginePreview::Graphics::Vulkan {

inline constexpr std::uint32_t kOverlayMaximumLines = 6;
inline constexpr std::uint32_t kOverlayCharactersPerLine = 16;
inline constexpr std::uint32_t kOverlayTextMargin = 12;
inline constexpr std::uint32_t kMaterialControlRows = 5;
inline constexpr std::uint32_t kCameraControlRows = 6;

struct PreviewOverlayLayout final {
    std::uint32_t scale = 1;
    std::uint32_t controlWidth = kOverlayCharactersPerLine * 4u;
    std::uint32_t materialPanelY = 0;
    std::uint32_t materialPanelHeight = kMaterialControlRows * 6u;
    std::uint32_t cameraPanelY = 0;
    std::uint32_t cameraPanelHeight = kCameraControlRows * 6u;
};

inline PreviewOverlayLayout CalculatePreviewOverlayLayout(std::uint32_t width,
                                                           std::uint32_t height) noexcept {
    const std::uint32_t widthScale = std::clamp(width / 360u, 1u, 3u);
    const std::uint32_t heightScale = height > 24u
        ? std::max(1u, (height - 24u) / 140u)
        : 1u;
    PreviewOverlayLayout layout{};
    layout.scale = std::min(widthScale, heightScale);
    layout.controlWidth = kOverlayCharactersPerLine * 4u * layout.scale;
    layout.materialPanelHeight = kMaterialControlRows * 6u * layout.scale;
    layout.cameraPanelHeight = kCameraControlRows * 6u * layout.scale;
    const std::uint32_t panelGap = 6u * layout.scale;
    layout.materialPanelY = height > layout.materialPanelHeight + kOverlayTextMargin
        ? height - layout.materialPanelHeight - kOverlayTextMargin
        : 0u;
    layout.cameraPanelY = layout.materialPanelY > layout.cameraPanelHeight + panelGap
        ? layout.materialPanelY - layout.cameraPanelHeight - panelGap
        : 0u;
    return layout;
}

}  // namespace EnginePreview::Graphics::Vulkan
