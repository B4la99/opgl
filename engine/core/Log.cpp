#include "core/Log.h"

#include <cstdio>

namespace logging {

void write(Level level, const char* fmt, ...) {
    const char* tag = level == Level::Info ? "[info] " : level == Level::Warn ? "[warn] " : "[error] ";
    FILE* out = level == Level::Info ? stdout : stderr;

    std::fputs(tag, out);
    va_list args;
    va_start(args, fmt);
    std::vfprintf(out, fmt, args);
    va_end(args);
    std::fputc('\n', out);
    std::fflush(out);
}

}  // namespace logging
