#include "core/process/app_id.h"

#include "core/base/parse.h"

#include <algorithm>
#include <array>

namespace argussweep {
namespace {

// Whether this can be the random part at the end of a unit's name.
bool isHexOrDigits(std::string_view text) noexcept
{
    return !text.empty() && std::ranges::all_of(text, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); });
}

// Desktop environments name app units  app[-LAUNCHER]-APPID-RANDOM.scope  or  app[-LAUNCHER]-APPID[@RANDOM].service
// (systemd's "Desktop Environments" document). Dashes inside a part are written \x2d.
std::string appFromUnit(std::string_view unit)
{
    constexpr std::string_view kPrefix = "app-";
    const std::size_t dot = unit.rfind('.');
    if (!unit.starts_with(kPrefix) || dot == std::string_view::npos || dot < kPrefix.size())
        return {};
    const bool scope = unit.substr(dot) == ".scope";
    std::string_view name = unit.substr(kPrefix.size(), dot - kPrefix.size());
    if (const std::size_t at = name.find('@'); at != std::string_view::npos)
        name = name.substr(0, at);
    else if (const std::size_t dash = name.rfind('-'); scope && dash != std::string_view::npos && isHexOrDigits(name.substr(dash + 1)))
        name = name.substr(0, dash);
    // What is left is APPID or LAUNCHER-APPID.
    if (const std::size_t dash = name.rfind('-'); dash != std::string_view::npos)
        name = name.substr(dash + 1);
    std::string app = unescape(name);
    constexpr std::string_view kAutostart = ".desktop";
    if (app.ends_with(kAutostart))
        app.resize(app.size() - kAutostart.size());
    return cleanText(app, 128);
}

}  // namespace

std::string_view cgroupPath(std::string_view cgroupFile) noexcept
{
    while (!cgroupFile.empty()) {
        const std::string_view line = nextLine(cgroupFile);
        if (line.starts_with("0::"))
            return line.substr(3);
    }
    return {};
}

std::string appIdFromCgroup(std::string_view path)
{
    // From the inside out: a terminal's tabs have groups of their own inside the app's group.
    std::string service;
    while (!path.empty()) {
        const std::size_t slash = path.rfind('/');
        const std::string_view part = slash == std::string_view::npos ? path : path.substr(slash + 1);
        path = slash == std::string_view::npos ? std::string_view{} : path.substr(0, slash);
        if (std::string app = appFromUnit(part); !app.empty())
            return app;
        if (service.empty() && part.ends_with(".service") && !part.starts_with("user@"))
            service = "unit:" + cleanText(unescape(part), 128);
    }
    return service;
}

}  // namespace argussweep
