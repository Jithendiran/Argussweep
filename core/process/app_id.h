// Which app a process belongs to, from the control group systemd put it in.
#pragma once
#include <string>
#include <string_view>

namespace argussweep {

// The path in /proc/PID/cgroup ("0::/user.slice/...").
[[nodiscard]] std::string_view cgroupPath(std::string_view cgroupFile) noexcept;
// "org.kde.dolphin" for an app started from the desktop, "unit:cups.service" for a service, empty when unknown.
[[nodiscard]] std::string appIdFromCgroup(std::string_view path);

}  // namespace argussweep
