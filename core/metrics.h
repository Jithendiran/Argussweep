// The catalogue of readings, and the types a reading is made of.
#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace argussweep {

enum class Unit : std::uint8_t { Text, Percent, Bytes, BytesPerSecond, BitsPerSecond, Hertz, Celsius, Watts, Volts, Seconds, Rpm, Count };

// Who may see a reading. Private: yours, but hidden on screen until asked for. Admin: only through the helper.
enum class Access : std::uint8_t { Anyone, Private, Admin };

// What kind of fact a reading is. A client can group the readings of any device by it, also of a kind it does not know.
enum class Section : std::uint8_t {
    Live,           // changes while you watch
    Total,          // a counter since the computer or the device was started
    Configuration,  // how it is set up now; could be set differently
    Hardware,       // what it is: does not change
    Health,         // wear, errors, protection
    Process,        // about one process
    Internal,       // a code for programs, not for people
};

// Never shown as 0 when a value is missing: the status says why.
enum class Status : std::uint8_t {
    Ok,
    Waiting,      // a rate needs a second reading
    NeedsAdmin,   // Linux refused; the helper can read it
    Unsupported,  // this hardware or driver does not report it
    Failed,       // could not be read this time
};

enum class MetricId : std::uint16_t {
#define ARGUSSWEEP_METRIC(name, id, label, unit, access, section, source, help) name,
#include "core/metrics.def"
#undef ARGUSSWEEP_METRIC
};

struct MetricInfo {
    MetricId metric;
    std::string_view id;
    std::string_view label;
    Unit unit;
    Access access;
    Section section;
    std::string_view source;
    std::string_view help;
};

// Every line of core/metrics.def.
[[nodiscard]] std::span<const MetricInfo> metricCatalogue() noexcept;
// What the catalogue says about one reading.
[[nodiscard]] const MetricInfo& metricInfo(MetricId metric) noexcept;

// One value of one device, or the reason why there is none.
struct Reading {
    MetricId metric;
    Status status;
    std::variant<double, std::string> value;  // base units: bytes, hertz, seconds ...

    // A number that was measured.
    static Reading number(MetricId metric, double value) { return {metric, Status::Ok, value}; }
    // A text that was read.
    static Reading text(MetricId metric, std::string value) { return {metric, Status::Ok, std::move(value)}; }
    // No value, and the reason.
    static Reading missing(MetricId metric, Status why) { return {metric, why, 0.0}; }
    // The text, or `why` when it is empty: most files of Linux are missing or empty when a part does not say something.
    static Reading maybeText(MetricId metric, std::string value, Status why = Status::Unsupported)
    {
        return value.empty() ? missing(metric, why) : text(metric, std::move(value));
    }
    // A number when there is one, else `why`.
    template <typename Number>
    static Reading maybe(MetricId metric, const std::optional<Number>& value, Status why = Status::Unsupported)
    {
        return value ? number(metric, static_cast<double>(*value)) : missing(metric, why);
    }
};

// Public texts of the enums, as used on D-Bus.
[[nodiscard]] std::string_view unitName(Unit unit) noexcept;
// "anyone", "private" or "admin".
[[nodiscard]] std::string_view accessName(Access access) noexcept;
// The section's public name, in small letters.
[[nodiscard]] std::string_view sectionName(Section section) noexcept;

}  // namespace argussweep
