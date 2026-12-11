#include "Core/Log.h"

#include "Engine/Core/Logger/Logger.h"

#include <cstdarg>

namespace EnginePreview::Core {
namespace {

using EnginePreview::EngineCore::Logging::LogLevel;
using EnginePreview::EngineCore::Logging::Logger;

}  // namespace

void LogVerbose(const char* format, ...) {
    std::va_list arguments;
    va_start(arguments, format);
    Logger::Global().WriteV(LogLevel::Verbose, format, arguments);
    va_end(arguments);
}

void LogInfo(const char* format, ...) {
    std::va_list arguments;
    va_start(arguments, format);
    Logger::Global().WriteV(LogLevel::Info, format, arguments);
    va_end(arguments);
}

void LogWarn(const char* format, ...) {
    std::va_list arguments;
    va_start(arguments, format);
    Logger::Global().WriteV(LogLevel::Warning, format, arguments);
    va_end(arguments);
}

void LogError(const char* format, ...) {
    std::va_list arguments;
    va_start(arguments, format);
    Logger::Global().WriteV(LogLevel::Error, format, arguments);
    va_end(arguments);
}

}  // namespace EnginePreview::Core
