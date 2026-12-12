#pragma once

#include "Graphics/Vulkan/OverlayLayout.h"

#include <cstdint>
#include <string_view>

namespace EnginePreview::Graphics {

// Which preview is active. Mirrors the app's scene indices but stays free of
// Android/Vulkan dependencies so the panel table can be unit tested on a host.
enum class ControlPanelScene : std::uint8_t {
    Material = 0,
    Earth = 1,
    Terrain = 2,
    Vehicle = 3,
};

enum class ControlPanelKind : std::uint8_t {
    None,
    Camera,
    Material,
};

// One resolved touch against the on-screen control panels.
struct ControlPanelHit final {
    ControlPanelKind panel = ControlPanelKind::None;
    std::uint32_t row = 0;
    bool rightHalf = false;

    bool IsValid() const noexcept { return panel != ControlPanelKind::None; }
};

struct VehiclePanelState final {
    bool running = true;
    bool followEnabled = true;
};

// Single source of truth for the panel text. The renderer draws these labels,
// the touch layer hit-tests them, and the tests assert their polarity markers.
inline constexpr std::uint32_t kControlPanelColumns = 13;
inline constexpr std::uint32_t kControlPanelRowHeightPixels = 6;

std::string_view CameraPanelLabel(std::uint32_t row) noexcept;
std::string_view ScenePanelLabel(ControlPanelScene scene,
                                 std::uint32_t row,
                                 const VehiclePanelState& vehicle) noexcept;
std::uint32_t CameraPanelRowCount() noexcept;
std::uint32_t ScenePanelRowCount(ControlPanelScene scene) noexcept;

// Character column of the '-' (decrease) and '+' (increase) markers inside a
// label. Returns false when the row is a single action with no polarity.
bool RowPolarityColumns(std::string_view label,
                        std::uint32_t& decreaseColumn,
                        std::uint32_t& increaseColumn) noexcept;

// Pixel X that separates the decrease and increase halves of a row. The split
// falls in the gap between the '-' and '+' glyphs instead of the middle of the
// panel, so neither glyph is bisected by the touch boundary.
float RowSplitOffsetPixels(std::string_view label, std::uint32_t scale) noexcept;

// Resolves a touch position in window pixels against both stacked panels.
ControlPanelHit HitControlPanel(const Vulkan::PreviewOverlayLayout& layout,
                                ControlPanelScene scene,
                                const VehiclePanelState& vehicle,
                                float x,
                                float y) noexcept;

// Row count of a panel kind, used by layout code and tests.
std::uint32_t ControlPanelRowCount(ControlPanelKind panel,
                                   ControlPanelScene scene) noexcept;

}  // namespace EnginePreview::Graphics
