#pragma once

#include <cstdarg>

namespace logging {

enum class Level { Info, Warn, Error };

void write(Level level, const char* fmt, ...);

}  // namespace logging

#define LOG_INFO(...) ::logging::write(::logging::Level::Info, __VA_ARGS__)
#define LOG_WARN(...) ::logging::write(::logging::Level::Warn, __VA_ARGS__)
#define LOG_ERROR(...) ::logging::write(::logging::Level::Error, __VA_ARGS__)
