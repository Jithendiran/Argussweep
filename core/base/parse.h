// Text helpers that never read outside the text they are given.
#pragma once
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace argussweep {

// Without the blanks at both ends.
[[nodiscard]] std::string_view trim(std::string_view text) noexcept;
// Up to the first line break.
[[nodiscard]] std::string_view firstLine(std::string_view text) noexcept;

// Cuts the next word / line off the front of `text`. Empty result: nothing left (words), or an empty line.
[[nodiscard]] std::string_view nextWord(std::string_view& text) noexcept;
// The next line, without its line break.
[[nodiscard]] std::string_view nextLine(std::string_view& text) noexcept;

// The whole text must be a number; "12 kB" is not. No locale, no exceptions, overflow gives nullopt.
template <typename Number>
[[nodiscard]] std::optional<Number> parseNumber(std::string_view text, int base = 10) noexcept
{
    Number value{};
    const char* const end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value, base);
    if (result.ec != std::errc{} || result.ptr != end || text.empty())
        return std::nullopt;
    return value;
}

// The same for numbers with decimals, written with a point.
[[nodiscard]] std::optional<double> parseDecimal(std::string_view text) noexcept;

// The text after "key:" on its own line, as in /proc/meminfo and /proc/PID/status.
[[nodiscard]] std::optional<std::string_view> findField(std::string_view text, std::string_view key) noexcept;
// "123 kB" -> 125952; a plain number is taken as bytes.
[[nodiscard]] std::optional<std::uint64_t> parseBytes(std::string_view text) noexcept;

// Makes text from other programs safe to show and to send: valid UTF-8, limited length, no control characters and none that turn
// the order of the text around.
// NUL separators (command lines) become spaces.
[[nodiscard]] std::string cleanText(std::string_view text, std::size_t limit);

// Undoes systemd's and mountinfo's escapes: \x2d and \040.
[[nodiscard]] std::string unescape(std::string_view text);

}  // namespace argussweep
