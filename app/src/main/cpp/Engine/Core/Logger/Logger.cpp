#include "Engine/Core/Logger/Logger.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <limits>

namespace EnginePreview::EngineCore::Logging {
namespace {

const char* LevelName(LogLevel level) noexcept {
    switch (level) {
        case LogLevel::Verbose: return "VERBOSE";
        case LogLevel::Info: return "INFO";
        case LogLevel::Warning: return "WARN";
        case LogLevel::Error: return "ERROR";
    }
    return "LOG";
}

}  // namespace

Logger& Logger::Global() noexcept {
    static Logger logger;
    return logger;
}

void Logger::SetSink(LogSink sink, void* context) noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    sink_ = sink;
    context_ = context;
}

void Logger::Write(LogLevel level, std::string_view message) const noexcept {
    LogSink sink = nullptr;
    void* context = nullptr;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        sink = sink_;
        context = context_;
    }

    if (sink != nullptr) {
        sink(level, message, context);
        return;
    }

    const std::size_t messageLength = std::min(
        message.size(), static_cast<std::size_t>(std::numeric_limits<int>::max()));
    const char* text = message.data() == nullptr ? "" : message.data();
    std::fprintf(stderr, "[EnginePreview][%s] %.*s\n", LevelName(level),
                 static_cast<int>(messageLength), text);
}

void Logger::WriteFormat(LogLevel level, const char* format, ...) const noexcept {
    std::va_list arguments;
    va_start(arguments, format);
    WriteV(level, format, arguments);
    va_end(arguments);
}

void Logger::WriteV(LogLevel level, const char* format, std::va_list arguments) const noexcept {
    if (format == nullptr) {
        return;
    }

    std::array<char, 1024> buffer{};
    std::va_list copiedArguments;
    va_copy(copiedArguments, arguments);
    const int written = std::vsnprintf(buffer.data(), buffer.size(), format, copiedArguments);
    va_end(copiedArguments);
    if (written < 0) {
        return;
    }

    const std::size_t messageLength = std::min(static_cast<std::size_t>(written), buffer.size() - 1);
    Write(level, std::string_view(buffer.data(), messageLength));
}

}  // namespace EnginePreview::EngineCore::Logging
