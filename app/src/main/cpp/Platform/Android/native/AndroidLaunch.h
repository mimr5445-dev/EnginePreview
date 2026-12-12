#pragma once

#include <string>

struct android_app;

namespace EnginePreview::Platform::Android {

inline constexpr const char* kLaunchSceneExtra = "dev.mimr5445.rm.extra.SCENE";

// Reads the scene id selected by the Android application shell. The native
// viewport remains a separate Activity so the Java UI never becomes a renderer.
std::string ReadLaunchSceneId(android_app* app);

}  // namespace EnginePreview::Platform::Android