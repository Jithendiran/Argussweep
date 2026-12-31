// The memory modules as udev publishes them to everybody (systemd's dmi_memory_id reads the firmware's table as root and
// keeps the facts, without serial numbers being needed by us). Lines of its database: "E:MEMORY_DEVICE_1_TYPE=DDR5".
#include "core/base/parse.h"
#include "core/collectors/collectors.h"

#include <algorithm>
#include <map>
#include <optional>
#include <set>

namespace argussweep {
namespace {

constexpr unsigned kMostSlots = 1024;  // the firmware's text is not trusted to be sensible
constexpr std::size_t kTextLimit = 128;

using Fields = std::map<std::string, std::string, std::less<>>;

// What the firmware left out it often says in words.
std::string value(const Fields& fields, std::string_view key)
{
    const auto found = fields.find(key);
    if (found == fields.end())
        return {};
    std::string text = cleanText(trim(found->second), kTextLimit);
    return text == "Unknown" || text == "Not Specified" || text == "None" ? std::string() : text;
}

// The text, or "not reported" when the firmware does not say it.
Reading textOrMissing(MetricId metric, std::string text)
{
    return text.empty() ? Reading::missing(metric, Status::Unsupported) : Reading::text(metric, std::move(text));
}

// A speed in million transfers a second; empty when it is missing or 0.
std::string rate(const Fields& fields, std::string_view key)
{
    const auto number = parseNumber<unsigned>(value(fields, key));
    return number && *number > 0 ? std::to_string(*number) + " MT/s" : std::string();
}

// What the channels with a module can move: each channel is 64 bits wide and moves that with every transfer. Only when
// the firmware names the channel of every module; never guessed.
void appendBandwidth(Device& summary, const std::map<unsigned, Fields>& slots)
{
    constexpr double kBytesPerTransfer = 8, kMega = 1e6;
    constexpr unsigned kWidth = 64;
    std::set<std::string> channels;
    std::optional<unsigned> configured, rated;  // the slowest module decides for all
    const auto slowest = [](std::optional<unsigned>& speed, const std::optional<unsigned>& one) {
        speed = one && *one > 0 ? std::min(speed.value_or(*one), *one) : 0;  // 0: a module does not say it
    };
    for (const auto& [index, fields] : slots) {
        if (value(fields, "PRESENT") == "0")
            continue;
        const std::string bank = value(fields, "BANK_LOCATOR");
        if (!bank.contains("CHANNEL") || parseNumber<unsigned>(value(fields, "DATA_WIDTH")) != kWidth)
            return;
        channels.insert(bank);
        if (configured != 0U)
            slowest(configured, parseNumber<unsigned>(value(fields, "CONFIGURED_SPEED_MTS")));
        if (rated != 0U)
            slowest(rated, parseNumber<unsigned>(value(fields, "SPEED_MTS")));
    }
    if (channels.empty())
        return;
    const std::string kind = std::to_string(channels.size()) + (channels.size() == 1 ? " channel" : " channels");
    const auto add = [&](MetricId speed, MetricId name, const std::optional<unsigned>& transfers) {
        const bool known = transfers && *transfers > 0;
        summary.readings.push_back(Reading::maybe(
            speed, known ? std::optional(*transfers * kMega * kBytesPerTransfer * static_cast<double>(channels.size())) : std::nullopt));
        summary.readings.push_back(Reading::maybeText(name, known ? kind : std::string()));
    };
    add(MetricId::MemoryBandwidth, MetricId::MemoryBandwidthKind, configured);
    add(MetricId::MemoryBandwidthMax, MetricId::MemoryBandwidthMaxKind, rated);
}

// One slot of the mainboard, with the module in it when there is one.
Device module(unsigned index, const Fields& fields)
{
    const auto bytes = parseNumber<std::uint64_t>(value(fields, "SIZE"));
    std::string slot = value(fields, "LOCATOR");
    const bool empty = value(fields, "PRESENT") == "0";
    return {"memory-module:" + std::to_string(index), empty ? "memory-slot" : "memory-module", "memory", slot.empty() ? "Memory slot" : std::move(slot),
            {
                empty ? Reading::number(MetricId::ModuleSize, 0)
                                                : Reading::maybe(MetricId::ModuleSize, bytes && *bytes > 0 ? std::optional(static_cast<double>(*bytes)) : std::nullopt),
                textOrMissing(MetricId::ModuleType, value(fields, "TYPE")),
                textOrMissing(MetricId::ModuleSpeed, rate(fields, "CONFIGURED_SPEED_MTS")),
                textOrMissing(MetricId::ModuleMaker, value(fields, "MANUFACTURER")),
                textOrMissing(MetricId::ModulePart, value(fields, "PART_NUMBER")),
                textOrMissing(MetricId::ModuleRatedSpeed, rate(fields, "SPEED_MTS")),
                textOrMissing(MetricId::ModuleForm, value(fields, "FORM_FACTOR")),
                textOrMissing(MetricId::ModuleDetail, value(fields, "TYPE_DETAIL")),
                textOrMissing(MetricId::ModuleTechnology, value(fields, "MEMORY_TECHNOLOGY")),
            }};
}

}  // namespace

std::vector<Device> memoryModules(std::string_view database)
{
    constexpr std::string_view kDevice = "E:MEMORY_DEVICE_", kSlots = "E:MEMORY_ARRAY_NUM_DEVICES=";
    std::map<unsigned, Fields> slots;
    std::optional<unsigned> declared;
    while (!database.empty()) {
        std::string_view line = nextLine(database);
        if (line.starts_with(kSlots)) {
            declared = parseNumber<unsigned>(line.substr(kSlots.size()));
            continue;
        }
        if (!line.starts_with(kDevice))
            continue;
        line.remove_prefix(kDevice.size());
        const std::size_t under = line.find('_'), equals = line.find('=');
        if (under == std::string_view::npos || equals == std::string_view::npos || under > equals)
            continue;
        const auto index = parseNumber<unsigned>(line.substr(0, under));
        if (index && *index < kMostSlots)
            slots[*index].insert_or_assign(std::string(line.substr(under + 1, equals - under - 1)), std::string(line.substr(equals + 1)));
    }

    std::vector<Device> out;
    std::size_t used = 0;
    for (const auto& [index, fields] : slots) {
        used += value(fields, "PRESENT") == "0" ? 0U : 1U;
        out.push_back(module(index, fields));
    }
    if (out.empty())
        return out;
    const std::size_t total = declared && *declared >= out.size() && *declared <= kMostSlots ? *declared : out.size();
    Device summary{"memory-hardware", "memory-hardware", "memory", "Memory hardware",
                   {Reading::number(MetricId::MemorySlotsUsed, static_cast<double>(used)),
                    Reading::number(MetricId::MemorySlotsTotal, static_cast<double>(total))}};
    // One line for all modules; where they differ, each value once.
    for (const MetricId metric : {MetricId::ModuleSpeed, MetricId::ModuleRatedSpeed, MetricId::ModuleForm, MetricId::ModuleType,
                                  MetricId::ModuleDetail, MetricId::ModuleTechnology}) {
        std::set<std::string> values;
        for (const Device& item : out) {
            const Reading& size = item.readings.front();
            if (size.status == Status::Ok && std::get<double>(size.value) == 0)
                continue;
            for (const Reading& reading : item.readings)
                if (reading.metric == metric && reading.status == Status::Ok)
                    values.insert(std::get<std::string>(reading.value));
        }
        std::string combined;
        for (const std::string& one : values)
            combined += (combined.empty() ? "" : " · ") + one;
        summary.readings.push_back(textOrMissing(metric, std::move(combined)));
    }
    appendBandwidth(summary, slots);
    out.push_back(std::move(summary));
    return out;
}

}  // namespace argussweep
