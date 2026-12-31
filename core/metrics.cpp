#include "core/metrics.h"

#include <array>

namespace argussweep {
namespace {

constexpr auto kCatalogue = std::to_array<MetricInfo>({
#define ARGUSSWEEP_METRIC(name, id, label, unit, access, section, source, help) \
    {MetricId::name, id, label, Unit::unit, Access::access, Section::section, source, help},
#include "core/metrics.def"
#undef ARGUSSWEEP_METRIC
});

// Checked by the compiler: two readings with one id would be mixed up by every client.
consteval bool idsAreUnique()
{
    for (std::size_t i = 0; i < kCatalogue.size(); ++i)
        for (std::size_t j = i + 1; j < kCatalogue.size(); ++j)
            if (kCatalogue[i].id == kCatalogue[j].id)
                return false;
    return true;
}
static_assert(idsAreUnique(), "two readings in metrics.def have the same public id");

}  // namespace

std::span<const MetricInfo> metricCatalogue() noexcept { return kCatalogue; }
const MetricInfo& metricInfo(MetricId metric) noexcept { return kCatalogue[static_cast<std::size_t>(metric)]; }

std::string_view unitName(Unit unit) noexcept
{
    switch (unit) {
    case Unit::Text: return "text";
    case Unit::Percent: return "percent";
    case Unit::Bytes: return "bytes";
    case Unit::BytesPerSecond: return "bytes/s";
    case Unit::BitsPerSecond: return "bits/s";
    case Unit::Hertz: return "hertz";
    case Unit::Celsius: return "celsius";
    case Unit::Watts: return "watts";
    case Unit::Volts: return "volts";
    case Unit::Seconds: return "seconds";
    case Unit::Rpm: return "rpm";
    case Unit::Count: return "count";
    }
    return "text";
}

std::string_view accessName(Access access) noexcept
{
    switch (access) {
    case Access::Anyone: return "anyone";
    case Access::Private: return "private";
    case Access::Admin: return "admin";
    }
    return "admin";
}

std::string_view sectionName(Section section) noexcept
{
    switch (section) {
    case Section::Live: return "live";
    case Section::Total: return "total";
    case Section::Configuration: return "configuration";
    case Section::Hardware: return "hardware";
    case Section::Health: return "health";
    case Section::Process: return "process";
    case Section::Internal: return "internal";
    }
    return "internal";
}

}  // namespace argussweep
