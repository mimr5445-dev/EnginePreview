#pragma once

#include <android/native_window.h>

#include "Core/RenderSettings.h"

namespace EnginePreview::Platform::Android {

// Draws a low-cost, static software status screen when Vulkan is unavailable.
// This keeps startup and rendering failures visible instead of leaving a blank
// NativeActivity surface.
bool DrawFallbackScreen(ANativeWindow* window,
                        const char* headline,
                        const char* detail,
                        const Core::Color& background,
                        const char* diagnosticsText = nullptr,
                        bool diagnosticsVisible = false) noexcept;

}  // namespace EnginePreview::Platform::Android
