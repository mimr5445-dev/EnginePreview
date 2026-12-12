#pragma once

#include <cstdint>
#include <string>

namespace EnginePreview::Platform::Android::Diagnostics {

struct Snapshot final {
    std::string renderType = "Fallback";
    std::string gpuName = "UNKNOWN";
    std::string driverInfo = "UNKNOWN";
    std::string sceneName = "UNKNOWN";
    double framesPerSecond = 0.0;
    double frameMilliseconds = 0.0;
    bool gpuTiming = false;
    std::uint32_t drawCalls = 0;
    std::uint64_t estimatedGpuMemoryBytes = 0;
    std::uint64_t frameCount = 0;
};

// Full file report is not constrained by the 13x8 in-game overlay.
std::string BuildReport(const Snapshot& snapshot, std::int64_t unixSeconds);
// The Vulkan overlay renders at most eight lines of thirteen characters.
std::string BuildOverlay(const Snapshot& snapshot, bool fileSaved);
bool SaveReport(const std::string& path, const std::string& report);

}  // namespace EnginePreview::Platform::Android::Diagnostics
