#pragma once

namespace EnginePreview::Core {

void LogVerbose(const char* format, ...);
void LogInfo(const char* format, ...);
void LogWarn(const char* format, ...);
void LogError(const char* format, ...);

}  // namespace EnginePreview::Core

#define EP_LOG_VERBOSE(...) ::EnginePreview::Core::LogVerbose(__VA_ARGS__)
#define EP_LOG_INFO(...) ::EnginePreview::Core::LogInfo(__VA_ARGS__)
#define EP_LOG_WARN(...) ::EnginePreview::Core::LogWarn(__VA_ARGS__)
#define EP_LOG_ERROR(...) ::EnginePreview::Core::LogError(__VA_ARGS__)
