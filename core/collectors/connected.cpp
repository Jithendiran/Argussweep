#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/base/pci_names.h"
#include "core/collectors/collectors.h"
#include "core/collectors/common.h"
#include "core/collectors/link.h"

#include <linux/input.h>
#include <map>
#include <set>

namespace argussweep {
namespace {

// The model name a monitor reports about itself (EDID); empty when it does not.
std::string displayName(const std::string& folder)
{
    // The base EDID block has four 18-byte descriptors, starting at offset 54.
    constexpr std::size_t kBlockSize = 128, kFirst = 54, kStep = 18;
    const auto edid = readFile(folder + "/edid", kBlockSize);
    if (!edid || edid->size() != kBlockSize || !std::string_view(*edid).starts_with(std::string_view("\0\xff\xff\xff\xff\xff\xff\0", 8)))
        return {};
    for (std::size_t i = kFirst; i + kStep <= kBlockSize - 1; i += kStep) {
        const std::string_view descriptor = std::string_view(*edid).substr(i, kStep);
        if (descriptor.starts_with(std::string_view("\0\0\0\xfc\0", 5)))
            return cleanText(trim(descriptor.substr(5)), 13);
    }
    return {};
}

// Mainboard and firmware, as far as the maker filled in their names.
void appendPlatform(const std::string& sys, std::vector<Device>& out)
{
    const std::string folder = sys + "/class/dmi/id/";
    const auto field = [&](const char* id) {
        std::string value = cleanText(readLine(folder + id), 128);
        return value == "To Be Filled By O.E.M." || value == "Default string" || value == "Not Specified" ? std::string() : value;
    };
    const auto add = [](Device& device, MetricId metric, std::string value) {
        if (!value.empty())
            device.readings.push_back(Reading::text(metric, std::move(value)));
    };
    std::string boardName = field("board_name");
    Device board{"platform:board", "platform", "", boardName.empty() ? "Motherboard" : std::move(boardName),
                 {Reading::text(MetricId::DeviceType, "mainboard")}};
    add(board, MetricId::DeviceMaker, field("board_vendor"));
    add(board, MetricId::BoardRevision, field("board_version"));
    if (board.name != "Motherboard" || board.readings.size() > 1)
        out.push_back(std::move(board));

    Device firmware{"platform:firmware", "platform", "", "BIOS / UEFI", {Reading::text(MetricId::DeviceType, "mainboard")}};
    add(firmware, MetricId::DeviceMaker, field("bios_vendor"));
    add(firmware, MetricId::FirmwareVersion, field("bios_version"));
    add(firmware, MetricId::FirmwareDate, field("bios_date"));
    if (firmware.readings.size() > 1)
        out.push_back(std::move(firmware));
}

class ConnectedCollector final : public Collector {
public:
    explicit ConnectedCollector(const SystemPaths& paths) : paths_(paths) {}
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Connected; }

    [[nodiscard]] std::vector<Device> collect(double) override
    {
        std::vector<Device> out;
        for (const std::string& connector : listFolder(paths_.sys + "/class/drm")) {
            const std::size_t dash = connector.find('-');
            if (!connector.starts_with("card") || dash == std::string::npos)
                continue;
            const std::string folder = paths_.sys + "/class/drm/" + connector;
            if (readLine(folder + "/status") != "connected")
                continue;
            const std::string port = connector.substr(dash + 1);
            std::string name = displayName(folder);
            if (name.empty())
                name = port;
            std::vector<Reading> readings{Reading::text(MetricId::DeviceType, "screen")};
            if (name != port)
                readings.push_back(Reading::text(MetricId::DisplayConnector, port));
            readings.push_back(Reading::maybeText(MetricId::DisplayMode, cleanText(readLine(folder + "/modes"), 32)));
            out.push_back({"display:" + connector, "display", "", std::move(name), std::move(readings)});
        }

        for (const std::string& id : listFolder(paths_.sys + "/bus/pci/devices")) {
            const std::string folder = paths_.sys + "/bus/pci/devices/" + id;
            const auto key = std::pair(readLine(folder + "/vendor"), readLine(folder + "/device"));
            if (key.first.empty() || key.second.empty())
                continue;
            if (!listFolder(folder + "/accel").empty())
                continue;  // the neural processor has a topic of its own
            auto [entry, isNew] = pci_.try_emplace(key);
            if (isNew)
                entry->second = pciName(paths_.pciIds, key.first, key.second);
            std::vector<Reading> readings{Reading::text(MetricId::DeviceType, "pci")};
            appendIdentity(readings, folder);
            appendLinks(readings, pcieLinks(folder));
            out.push_back({"pci:" + id, "pci", "", entry->second, std::move(readings)});
        }

        for (const std::string& id : listFolder(paths_.sys + "/bus/thunderbolt/devices")) {
            if (!id.contains('-') || id.ends_with("-0") || id.contains(':'))
                continue;  // domains, host routers and alternate modes are not peripherals
            const std::string folder = paths_.sys + "/bus/thunderbolt/devices/" + id;
            std::string name = cleanText(readLine(folder + "/device_name"), 128);
            if (name.empty())
                name = id;
            std::vector<Reading> readings{Reading::text(MetricId::DeviceType, "thunderbolt")};
            if (std::string maker = cleanText(readLine(folder + "/vendor_name"), 128); !maker.empty())
                readings.push_back(Reading::text(MetricId::DeviceMaker, std::move(maker)));
            appendLinks(readings, thunderboltLinks(folder));
            out.push_back({"thunderbolt:" + id, "thunderbolt", "", std::move(name), std::move(readings)});
        }
        std::set<std::string> controls;  // two power buttons are one line
        for (const std::string& id : listFolder(paths_.sys + "/class/input")) {
            if (!id.starts_with("input") || !parseNumber<unsigned>(std::string_view(id).substr(5)))
                continue;
            const std::string folder = paths_.sys + "/class/input/" + id;
            const auto bus = parseNumber<unsigned>(readLine(folder + "/id/bustype"), 16);
            if (!bus || *bus == 0 || *bus == BUS_USB || *bus == BUS_BLUETOOTH || *bus == BUS_VIRTUAL)
                continue;  // USB and Bluetooth already have their own entries; virtual input is not hardware
            std::string name = cleanText(readLine(folder + "/name"), 128);
            if (name.empty())
                continue;
            // The computer's own buttons and beeper (ACPI and the old ISA bus) are part of the case.
            const bool builtIn = *bus == BUS_HOST || *bus == BUS_ISA;
            if (builtIn && !controls.insert(name).second)
                continue;
            const char* const kind = builtIn ? "control" : "input";
            out.push_back({std::string(kind) + ":" + id, kind, "", std::move(name), {Reading::text(MetricId::DeviceType, kind)}});
        }
        appendPlatform(paths_.sys, out);
        return out;
    }

    void rest() noexcept override { pci_.clear(); }

private:
    SystemPaths paths_;
    std::map<std::pair<std::string, std::string>, std::string> pci_;
};

}  // namespace

std::unique_ptr<Collector> makeConnectedCollector(const SystemPaths& paths) { return std::make_unique<ConnectedCollector>(paths); }

}  // namespace argussweep
