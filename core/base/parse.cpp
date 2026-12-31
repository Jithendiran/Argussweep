#include "core/base/parse.h"

#include "core/constants.h"

#include <algorithm>

namespace argussweep {
namespace {

constexpr std::string_view kBlanks = " \t\r\n";
constexpr std::string_view kReplacement = "\xEF\xBF\xBD";  // U+FFFD

// Signs that are invisible and change the order of the text around them, or are old control characters. With them a
// program could make its name look like another one ("exe.gpj" as "jpg.exe").
bool isDeceptive(std::string_view character) noexcept
{
    const auto byte = [&](std::size_t i) { return static_cast<unsigned char>(character[i]); };
    if (character.size() == 2)
        return byte(0) == 0xC2 && byte(1) < 0xA0;  // U+0080 to U+009F
    if (character.size() != 3 || byte(0) != 0xE2)
        return false;
    return (byte(1) == 0x80 && byte(2) >= 0xA8 && byte(2) <= 0xAE)      // U+2028 to U+202E: line ends, overrides
           || (byte(1) == 0x81 && byte(2) >= 0xA6 && byte(2) <= 0xA9);  // U+2066 to U+2069: isolates
}

// Length of the valid UTF-8 character at the front of `text`, or 0.
std::size_t utf8Length(std::string_view text) noexcept
{
    const auto byte = [&](std::size_t i) { return static_cast<unsigned char>(text[i]); };
    const unsigned char lead = byte(0);
    if (lead < 0x80)
        return 1;
    const std::size_t length = lead >= 0xC2 && lead <= 0xDF ? 2 : (lead & 0xF0) == 0xE0 ? 3 : lead >= 0xF0 && lead <= 0xF4 ? 4 : 0;
    if (length == 0 || text.size() < length)
        return 0;
    for (std::size_t i = 1; i < length; ++i)
        if ((byte(i) & 0xC0) != 0x80)
            return 0;
    // Overlong forms, surrogates and values above U+10FFFF are not valid UTF-8 (D-Bus would drop the connection).
    const unsigned char second = byte(1);
    const bool invalid = (lead == 0xE0 && second < 0xA0) || (lead == 0xED && second > 0x9F) || (lead == 0xF0 && second < 0x90)
                         || (lead == 0xF4 && second > 0x8F);
    return invalid ? 0 : length;
}

// Takes everything before `end` off the front of `text`, and drops `skip` more characters.
std::string_view cut(std::string_view& text, std::size_t end, std::size_t skip) noexcept
{
    const std::string_view head = text.substr(0, end);
    text.remove_prefix(std::min(text.size(), end + skip));
    return head;
}

}  // namespace

std::string_view trim(std::string_view text) noexcept
{
    const std::size_t begin = text.find_first_not_of(kBlanks);
    if (begin == std::string_view::npos)
        return {};
    return text.substr(begin, text.find_last_not_of(kBlanks) - begin + 1);
}

std::string_view firstLine(std::string_view text) noexcept { return text.substr(0, std::min(text.size(), text.find('\n'))); }

std::string_view nextWord(std::string_view& text) noexcept
{
    text.remove_prefix(std::min(text.size(), text.find_first_not_of(kBlanks)));
    return cut(text, std::min(text.size(), text.find_first_of(kBlanks)), 0);
}

std::string_view nextLine(std::string_view& text) noexcept { return cut(text, std::min(text.size(), text.find('\n')), 1); }

std::optional<double> parseDecimal(std::string_view text) noexcept
{
    double value = 0;
    const char* const end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value, std::chars_format::fixed);
    if (text.empty() || result.ec != std::errc{} || result.ptr != end)
        return std::nullopt;
    return value;
}

std::optional<std::string_view> findField(std::string_view text, std::string_view key) noexcept
{
    while (!text.empty()) {
        const std::string_view line = nextLine(text);
        if (line.size() > key.size() && line.starts_with(key) && line[key.size()] == ':')
            return trim(line.substr(key.size() + 1));
    }
    return std::nullopt;
}

std::optional<std::uint64_t> parseBytes(std::string_view text) noexcept
{
    const auto number = parseNumber<std::uint64_t>(nextWord(text));
    if (!number)
        return std::nullopt;
    const std::string_view unit = trim(text);
    if (unit.empty())
        return number;
    if (unit != "kB" || *number > UINT64_MAX / kKiB)
        return std::nullopt;
    return *number * kKiB;
}

std::string cleanText(std::string_view text, std::size_t limit)
{
    while (!text.empty() && (text.back() == '\0' || text.back() == '\n'))
        text.remove_suffix(1);
    std::string out;
    out.reserve(std::min(text.size(), limit));
    while (!text.empty() && out.size() < limit) {
        const std::size_t length = utf8Length(text);
        if (length == 0) {
            out += kReplacement;
            text.remove_prefix(1);
            continue;
        }
        const auto lead = static_cast<unsigned char>(text.front());
        if (lead < 0x20 || lead == 0x7F)
            out += ' ';
        else if (isDeceptive(text.substr(0, length)))
            out += kReplacement;
        else
            out += text.substr(0, length);
        text.remove_prefix(length);
    }
    return out;
}

std::string unescape(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    while (!text.empty()) {
        if (text.front() == '\\' && text.size() >= 4) {
            const bool hex = text[1] == 'x';
            const std::string_view digits = hex ? text.substr(2, 2) : text.substr(1, 3);
            if (const auto code = parseNumber<unsigned>(digits, hex ? 16 : 8); code && *code != 0 && *code <= 0xFF) {
                out += static_cast<char>(*code);
                text.remove_prefix(4);
                continue;
            }
        }
        out += text.front();
        text.remove_prefix(1);
    }
    return out;
}

}  // namespace argussweep
