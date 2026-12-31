#include "bus/log.h"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace argussweep::log {
namespace {

// How much is written, from ARGUSSWEEP_LOG: "debug" for everything, else all but that.
Level levelFromEnvironment()
{
    const char* const text = std::getenv("ARGUSSWEEP_LOG");
    return text != nullptr && std::string_view(text) == "debug" ? Level::Debug : Level::Info;
}

// The numbers systemd understands at the start of a line (sd-daemon(3)).
const char* prefix(Level level)
{
    switch (level) {
    case Level::Error: return "<3>error: ";
    case Level::Warning: return "<4>warning: ";
    case Level::Info: return "<6>";
    case Level::Debug: return "<7>debug: ";
    }
    return "";
}

}  // namespace

bool enabled(Level level) noexcept
{
    static const Level limit = levelFromEnvironment();
    return level <= limit;
}

void write(Level level, std::string_view text)
{
    if (!enabled(level))
        return;
    const std::string line = prefix(level) + std::string(text) + "\n";
    std::fputs(line.c_str(), stderr);
}

}  // namespace argussweep::log
