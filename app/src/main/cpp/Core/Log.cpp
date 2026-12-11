#include "Core/Log.h"

#include <android/log.h>

#include <cstdarg>

namespace EnginePreview::Core {
namespace {

constexpr char kLogTag[] = "EnginePreview";

void LogMessage(int priority, const char* format, std::va_list arguments) {
    __android_log_vprint(priority, kLogTag, format, arguments);
}

}  // namespace

void LogVerbose(const char* format, ...) {
    std::va_list arguments;
    va_start(arguments, format);
    LogMessage(ANDROID_LOG_VERBOSE, format, arguments);
    va_end(arguments);
}

void LogInfo(const char* format, ...) {
    std::va_list arguments;
    va_start(arguments, format);
    LogMessage(ANDROID_LOG_INFO, format, arguments);
    va_end(arguments);
}

void LogWarn(const char* format, ...) {
    std::va_list arguments;
    va_start(arguments, format);
    LogMessage(ANDROID_LOG_WARN, format, arguments);
    va_end(arguments);
}

void LogError(const char* format, ...) {
    std::va_list arguments;
    va_start(arguments, format);
    LogMessage(ANDROID_LOG_ERROR, format, arguments);
    va_end(arguments);
}

}  // namespace EnginePreview::Core
