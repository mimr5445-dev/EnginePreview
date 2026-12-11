#pragma once

#include <cstdarg>
#include <mutex>
#include <string_view>

namespace EnginePreview::EngineCore::Logging {

enum class LogLevel {
    Verbose,
    Info,
    Warning,
    Error,
};

using LogSink = void (*)(LogLevel level, std::string_view message, void* context) noexcept;

// Platform-neutral logger. The Android host installs a logcat sink; tests and
// other hosts can install their own sink or use the stderr default.
class Logger final {
public:
    static Logger& Global() noexcept;

    void SetSink(LogSink sink, void* context = nullptr) noexcept;
    void Write(LogLevel level, std::string_view message) const noexcept;
    void WriteFormat(LogLevel level, const char* format, ...) const noexcept;
    void WriteV(LogLevel level, const char* format, std::va_list arguments) const noexcept;

private:
    mutable std::mutex mutex_;
    LogSink sink_ = nullptr;
    void* context_ = nullptr;
};

}  // namespace EnginePreview::EngineCore::Logging
