#include "Platform/Android/native/AndroidDiagnostics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

namespace EnginePreview::Platform::Android::Diagnostics {
namespace {

std::string Safe(std::string value) {
    for (char& character : value) {
        if (character == '\n' || character == '\r' || character == '\t') {
            character = ' ';
        }
    }
    return value;
}

std::string Truncate(const std::string& value, std::size_t maximum) {
    return value.size() <= maximum ? value : value.substr(0, maximum);
}

}  // namespace

std::string BuildReport(const Snapshot& snapshot, std::int64_t unixSeconds) {
    std::string report = "RM DIAGNOSTICS\n";
    report += "timestamp_unix=" + std::to_string(unixSeconds) + "\n";
    report += "render=" + Safe(snapshot.renderType) + "\n";
    report += "gpu=" + Safe(snapshot.gpuName) + "\n";
    report += "driver=" + Safe(snapshot.driverInfo) + "\n";
    report += "scene=" + Safe(snapshot.sceneName) + "\n";
    report += "fps=" + std::to_string(snapshot.framesPerSecond) + "\n";
    report += "frame_ms=" + std::to_string(snapshot.frameMilliseconds) + "\n";
    report += std::string("timing=") + (snapshot.gpuTiming ? "GPU_TIMESTAMP" : "ENGINE_DELTA") + "\n";
    report += "draw_calls=" + std::to_string(snapshot.drawCalls) + "\n";
    report += "gpu_memory_estimate_bytes=" +
              std::to_string(snapshot.estimatedGpuMemoryBytes) + "\n";
    report += "frame_count=" + std::to_string(snapshot.frameCount) + "\n";
    return report;
}

std::string BuildOverlay(const Snapshot& snapshot, bool fileSaved) {
    const double safeFps = std::isfinite(snapshot.framesPerSecond)
        ? std::clamp(snapshot.framesPerSecond, 0.0, 999.0) : 0.0;
    const double safeFrameMs = std::isfinite(snapshot.frameMilliseconds)
        ? std::clamp(snapshot.frameMilliseconds, 0.0, 999.0) : 0.0;
    const std::uint64_t memoryMiB = snapshot.estimatedGpuMemoryBytes / (1024u * 1024u);
    std::array<char, 32> line{};
    std::array<std::string, 8> lines{};
    lines[0] = "DIAGNOSTICS";
    lines[1] = snapshot.renderType == "Vulkan" ? "VULKAN" : "FALLBACK";
    lines[2] = "G:" + Truncate(Safe(snapshot.gpuName), 11);
    lines[3] = "D:" + Truncate(Safe(snapshot.driverInfo), 11);
    std::snprintf(line.data(), line.size(), "FPS%03d %03dMS",
                  static_cast<int>(std::lround(safeFps)),
                  static_cast<int>(std::lround(safeFrameMs)));
    lines[4] = line.data();
    std::snprintf(line.data(), line.size(), "DRAW %u", snapshot.drawCalls);
    lines[5] = line.data();
    std::snprintf(line.data(), line.size(), "MEM %lluMB",
                  static_cast<unsigned long long>(std::min<std::uint64_t>(memoryMiB, 999999u)));
    lines[6] = line.data();
    lines[7] = fileSaved ? "FILE SAVED" : "FILE ERROR";

    std::string overlay;
    for (std::size_t index = 0; index < lines.size(); ++index) {
        if (index != 0u) {
            overlay.push_back('\n');
        }
        overlay += Truncate(lines[index], 13);
    }
    return overlay;
}

bool SaveReport(const std::string& path, const std::string& report) {
    if (path.empty()) {
        return false;
    }
    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) {
        return false;
    }
    const std::size_t written = std::fwrite(report.data(), 1u, report.size(), file);
    const bool closed = std::fclose(file) == 0;
    return written == report.size() && closed;
}

}  // namespace EnginePreview::Platform::Android::Diagnostics
