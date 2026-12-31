// One line per event on standard error, which systemd puts in the journal. ARGUSSWEEP_LOG=debug shows more.
#pragma once
#include <format>
#include <string_view>

namespace argussweep::log {

enum class Level { Error, Warning, Info, Debug };
// Writes one line for the journal. Never personal data: people paste logs into bug reports.
void write(Level level, std::string_view text);
// Whether lines of this level are written, so that costly texts are not made for nothing.
[[nodiscard]] bool enabled(Level level) noexcept;

// Something did not work.
template <typename... Args>
void error(std::format_string<Args...> text, Args&&... args) { write(Level::Error, std::format(text, std::forward<Args>(args)...)); }
// Something worth knowing later, such as an action on a process.
template <typename... Args>
void info(std::format_string<Args...> text, Args&&... args) { write(Level::Info, std::format(text, std::forward<Args>(args)...)); }
// Only with ARGUSSWEEP_LOG=debug.
template <typename... Args>
void debug(std::format_string<Args...> text, Args&&... args)
{
    if (enabled(Level::Debug))
        write(Level::Debug, std::format(text, std::forward<Args>(args)...));
}

}  // namespace argussweep::log
