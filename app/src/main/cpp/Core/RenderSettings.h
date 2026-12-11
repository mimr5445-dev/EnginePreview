#pragma once

namespace EnginePreview::Core {

struct Color {
    float red;
    float green;
    float blue;
    float alpha;
};

struct RenderSettings {
    // Adjust this color to change the clear color used by both render paths.
    Color background{0.025f, 0.035f, 0.060f, 1.0f};
};

}  // namespace EnginePreview::Core
