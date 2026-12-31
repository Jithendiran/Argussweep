#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/collectors/collectors.h"
#include "core/collectors/common.h"

#include <algorithm>
#include <array>

namespace argussweep {
namespace {

struct Channel {
    std::string_view prefix;
    std::string_view suffix;
    MetricId metric;
    double scale;
};
constexpr std::array kChannels{
    Channel{"temp", "_input", MetricId::SensorTemperature, kMilli},
    Channel{"fan", "_input", MetricId::SensorFan, 1.0},
    Channel{"power", "_average", MetricId::SensorPower, kMicro},
    Channel{"power", "_input", MetricId::SensorPower, kMicro},
    Channel{"in", "_input", MetricId::SensorVoltage, kMilli},
};

// Names people understand for common chips, in the order of the list; anything else comes last with the driver's name.
constexpr std::string_view kBoard = "mainboard";
struct ChipName {
    std::string_view driver;
    std::string_view name;
    std::string_view type;  // the part of the computer it measures
};
constexpr std::array kChips{
    ChipName{"k10temp", "Processor", "processor"},  ChipName{"coretemp", "Processor", "processor"},
    ChipName{"amdgpu", "Graphics", "graphics"},     ChipName{"spd5118", "Memory module", "memory"},
    ChipName{"jc42", "Memory module", "memory"},    ChipName{"nvme", "NVMe drive", "nvme"},
    ChipName{"drivetemp", "Drive", "drive"},        ChipName{"r8169", "Ethernet", "ethernet"},
    ChipName{"mt7921", "Wi-Fi", "wifi"},            ChipName{"iwlwifi", "Wi-Fi", "wifi"},
    ChipName{"acpitz", "Mainboard", kBoard},
};

// What the short codes of these chips stand for. "" : the chip's name alone says it.
struct LabelName {
    std::string_view label, name;
};
constexpr std::array kLabels{
    LabelName{"Composite", ""},          LabelName{"Tctl", ""},
    LabelName{"Tdie", "chip"},           LabelName{"Package id 0", ""},
    LabelName{"edge", ""},               LabelName{"junction", "hottest spot"},
    LabelName{"mem", "memory"},          LabelName{"vddgfx", "voltage"},
    LabelName{"vddnb", "system voltage"}, LabelName{"PPT", "power"},
    LabelName{"slowPPT", "power"},       LabelName{"fastPPT", "peak power"},
    LabelName{"Sensor 1", "sensor 1"},   LabelName{"Sensor 2", "sensor 2"},
    LabelName{"Sensor 3", "sensor 3"},
};

// The place of a chip in kChips; behind all others when it is not in the list.
std::size_t placeOfChip(std::string_view driver)
{
    return static_cast<std::size_t>(std::ranges::find_if(kChips, [&](const ChipName& chip) { return driver.starts_with(chip.driver); }) - kChips.begin());
}

// What a chip's label stands for; the label itself when it is not in the list.
std::string_view nameOfLabel(std::string_view label)
{
    const auto known = std::ranges::find(kLabels, label, &LabelName::label);
    return known == kLabels.end() ? label : known->name;
}

class SensorsCollector final : public Collector {
public:
    explicit SensorsCollector(const SystemPaths& paths) : sys_(paths.sys) {}
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Sensors; }

    [[nodiscard]] std::vector<Device> collect(double) override
    {
        std::vector<Device> out;
        const std::string base = sys_ + "/class/hwmon/";
        std::vector<Chip> chips;
        for (const std::string& id : listFolder(base)) {
            const std::string driver = readLine(base + id + "/name");
            chips.push_back({base + id, id, driver, placeOfChip(driver)});
        }
        std::ranges::stable_sort(chips, {}, &Chip::place);
        for (const Chip& chip : chips) {
            const bool known = chip.place < kChips.size();
            const std::string_view type = known ? kChips[chip.place].type : std::string_view();
            // What the board measures is a page of its own; a drive's temperature belongs to the drive.
            const char* const kind = type.empty() || type == kBoard ? "sensor" : "part-sensor";
            std::string title = known ? std::string(kChips[chip.place].name) : cleanText(chip.driver, 64);
            // Two drives or memory modules: which one is which must be visible.
            const auto same = [&](const Chip& other) { return known ? other.place == chip.place : other.driver == chip.driver; };
            if (std::ranges::count_if(chips, same) > 1)
                title += " " + std::to_string(1 + std::count_if(chips.cbegin(), chips.cbegin() + (&chip - chips.data()), same));
            const std::vector<std::string> files = listFolder(chip.folder);
            const std::size_t first = out.size();
            const std::string group = "sensor-chip:" + chip.driver + ":" + chip.id;
            for (const std::string& file : files)
                appendChannel(chip, kind, group, title, file, files, out);
            // Files come by name ("in0" before "temp1"); people look for the temperature first.
            std::ranges::stable_sort(out.begin() + static_cast<std::ptrdiff_t>(first), out.end(), {},
                                     [](const Device& sensor) { return sensor.readings.front().metric; });
            if (known)
                for (std::size_t i = first; i < out.size(); ++i)
                    out[i].readings.push_back(Reading::text(MetricId::DeviceType, std::string(type)));
            if (out.size() != first)
                out.push_back({group, "sensor-chip", "", title, {}});
        }
        return out;
    }

private:
    struct Chip {
        std::string folder, id, driver;
        std::size_t place;
    };

    // Adds the sensor behind one file, if the file is a measured value.
    static void appendChannel(const Chip& chip, const char* kind, const std::string& group, const std::string& title, const std::string& file,
                              const std::vector<std::string>& files, std::vector<Device>& out)
    {
        for (const Channel& channel : kChannels) {
            if (!file.starts_with(channel.prefix) || !file.ends_with(channel.suffix))
                continue;
            const std::string stem = file.substr(0, file.size() - channel.suffix.size());
            if (!parseNumber<unsigned>(std::string_view(stem).substr(channel.prefix.size())))
                continue;
            // One reading per sensor: the average is preferred when a chip gives both.
            if (channel.suffix == "_input" && channel.prefix == "power" && std::ranges::contains(files, stem + "_average"))
                continue;
            const std::string label(nameOfLabel(cleanText(readLine(chip.folder + "/" + stem + "_label"), 64)));
            // hwmonN numbers can change at every start, so the id also carries the driver's name.
            out.push_back({"sensor:" + chip.driver + ":" + chip.id + ":" + stem, kind, group,
                           title + (label.empty() ? "" : " · " + label),
                           {Reading::maybe(channel.metric, readScaled(chip.folder + "/" + file, channel.scale), Status::Failed)}});
            return;
        }
    }

    std::string sys_;
};

}  // namespace

std::unique_ptr<Collector> makeSensorsCollector(const SystemPaths& paths) { return std::make_unique<SensorsCollector>(paths); }

}  // namespace argussweep
