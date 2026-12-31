#include "core/collectors/common.h"

#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/collectors/collectors.h"

#include <algorithm>
#include <filesystem>

namespace argussweep {

std::string hwmonFolder(const std::string& sys, const std::string& deviceFolder)
{
    std::error_code error;
    const std::string device = std::filesystem::canonical(deviceFolder, error).string();
    if (error || device.empty())
        return {};
    const std::string base = sys + "/class/hwmon/";
    for (const std::string& name : listFolder(base)) {
        const std::string folder = std::filesystem::canonical(base + name, error).string();
        if (!error && folder.starts_with(device + "/"))
            return base + name;
    }
    return {};
}

std::optional<double> hwmonTemperature(const std::string& sys, const std::string& deviceFolder)
{
    const std::string folder = hwmonFolder(sys, deviceFolder);
    return folder.empty() ? std::nullopt : readScaled(folder + "/temp1_input", kMilli);
}

std::optional<double> readScaled(const std::string& path, double scale)
{
    const auto value = readSigned(path);
    return value ? std::optional(static_cast<double>(*value) * scale) : std::nullopt;
}

void appendIdentity(std::vector<Reading>& readings, const std::string& deviceFolder)
{
    readings.push_back(Reading::maybeText(MetricId::DeviceDriver, linkName(deviceFolder + "/driver")));
    readings.push_back(Reading::maybeText(MetricId::DeviceModule, linkName(deviceFolder + "/driver/module")));
    std::error_code error;
    const std::string place = std::filesystem::canonical(deviceFolder, error).filename().string();
    readings.push_back(Reading::maybeText(MetricId::DeviceLocation, error ? std::string() : place));
}

std::string chosenWord(std::string_view choices)
{
    const std::size_t open = choices.find('['), close = choices.find(']', open == std::string_view::npos ? 0 : open);
    return open == std::string_view::npos || close == std::string_view::npos ? std::string() : std::string(choices.substr(open + 1, close - open - 1));
}

std::optional<double> pressurePercent(const std::string& path)
{
    constexpr std::string_view kKey = "avg10=";
    std::string line = readLine(path);
    std::string_view rest(line);
    while (!rest.empty())
        if (const auto word = nextWord(rest); word.starts_with(kKey))
            return parseDecimal(word.substr(kKey.size()));
    return std::nullopt;
}

std::optional<double> percentOf(std::optional<double> part, std::optional<double> whole)
{
    if (!part || !whole || *whole <= 0)
        return std::nullopt;
    return *part / *whole * kPercent;
}

std::optional<double> memoryField(std::string_view meminfo, std::string_view key)
{
    const auto value = findField(meminfo, key);
    const auto bytes = value ? parseBytes(*value) : std::nullopt;
    return bytes ? std::optional(static_cast<double>(*bytes)) : std::nullopt;
}

std::optional<std::uint64_t> vmstatField(std::string_view vmstat, std::string_view key)
{
    while (!vmstat.empty()) {
        std::string_view line = nextLine(vmstat);
        if (nextWord(line) == key)
            return parseNumber<std::uint64_t>(nextWord(line));
    }
    return std::nullopt;
}

KernelMemory kernelMemory(std::string_view meminfo)
{
    const auto field = [&](std::string_view key) { return memoryField(meminfo, key); };
    KernelMemory out;
    out.freeable = field("SReclaimable");
    out.objects = field("SUnreclaim");
    out.stacks = field("KernelStack");
    out.perCpu = field("Percpu");
    out.pageTables = field("PageTables");
    if (out.pageTables)
        *out.pageTables += field("SecPageTables").value_or(0);
    // VmallocUsed contains the stacks (CONFIG_VMAP_STACK, on for every common 64-bit kernel).
    if (const auto large = field("VmallocUsed"))
        out.drivers = std::max(0.0, *large - out.stacks.value_or(0));
    if (out.freeable && out.objects) {
        double sum = 0;
        for (const auto& part : {out.freeable, out.objects, out.drivers, out.pageTables, out.stacks, out.perCpu})
            sum += part.value_or(0);
        out.total = sum;
    }
    return out;
}

std::vector<std::unique_ptr<Collector>> makeHardwareCollectors(const SystemPaths& paths)
{
    std::vector<std::unique_ptr<Collector>> all;
#define ARGUSSWEEP_HARDWARE(name) all.push_back(make##name##Collector(paths));
#include "core/collectors/hardware.def"
#undef ARGUSSWEEP_HARDWARE
    return all;
}

}  // namespace argussweep
