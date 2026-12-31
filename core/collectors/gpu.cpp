#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/base/pci_names.h"
#include "core/collectors/collectors.h"
#include "core/collectors/common.h"
#include "core/collectors/link.h"

#include <map>

namespace argussweep {
namespace {

constexpr std::string_view kAmd = "0x1002";

class GpuCollector final : public Collector {
public:
    explicit GpuCollector(const SystemPaths& paths) : paths_(paths), sys_(paths.sys) {}
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Gpu; }

    [[nodiscard]] std::vector<Device> collect(double) override
    {
        std::vector<Device> out;
        for (const std::string& card : listFolder(sys_ + "/class/drm")) {
            // "card0" is a graphics device; "card0-HDMI-A-1" is one of its sockets.
            if (!card.starts_with("card") || !parseNumber<unsigned>(std::string_view(card).substr(4)))
                continue;
            const std::string device = sys_ + "/class/drm/" + card + "/device";
            // Reading a sleeping card would wake it up, and a laptop would lose battery for it. Asleep means not busy.
            if (readLine(device + "/power/runtime_status") == "suspended") {
                out.push_back({"gpu:" + card, "gpu", "", name(card, device),
                               {Reading::number(MetricId::GpuUsage, 0), Reading::missing(MetricId::GpuTemperature, Status::Waiting),
                                Reading::missing(MetricId::GpuPower, Status::Waiting)}});
                appendIdentity(out.back().readings, device);
                appendLinks(out.back().readings, pcieLinks(device));  // says "not reported" without asking the card
                continue;
            }
            const std::string sensors = hwmonFolder(sys_, device);
            const auto sensor = [&](const char* file, double scale) {
                return sensors.empty() ? std::nullopt : readScaled(sensors + "/" + file, scale);
            };
            auto power = sensor("power1_average", kMicro);
            if (!power)
                power = sensor("power1_input", kMicro);
            // Two chips could give the same channel another meaning: the label decides.
            const auto voltage = [&](const std::string& channel, std::string_view label) {
                return !sensors.empty() && readLine(sensors + "/" + channel + "_label") == label ? readScaled(sensors + "/" + channel + "_input", kMilli) : std::nullopt;
            };
            std::string link = readLine(device + "/current_link_speed");  // "16.0 GT/s PCIe"
            if (const std::string lanes = readLine(device + "/current_link_width"); !link.empty() && !lanes.empty() && lanes != "0")
                link += " ×" + lanes;
            if (link.starts_with("Unknown"))
                link.clear();
            out.push_back({"gpu:" + card, "gpu", "", name(card, device),
                           {
                               // Only some drivers report these. Others get "not reported", never 0.
                               Reading::maybe(MetricId::GpuUsage, readUnsigned(device + "/gpu_busy_percent")),
                               Reading::maybe(MetricId::GpuVideoUsage, readUnsigned(device + "/vcn_busy_percent")),
                               Reading::maybe(MetricId::GpuVramUsed, readUnsigned(device + "/mem_info_vram_used")),
                               Reading::maybe(MetricId::GpuVramTotal, readUnsigned(device + "/mem_info_vram_total")),
                               Reading::maybe(MetricId::GpuSharedUsed, readUnsigned(device + "/mem_info_gtt_used")),
                               Reading::maybe(MetricId::GpuSharedTotal, readUnsigned(device + "/mem_info_gtt_total")),
                               Reading::maybe(MetricId::GpuFrequency, sensor("freq1_input", 1.0)),
                               Reading::maybe(MetricId::GpuTemperature, sensor("temp1_input", kMilli)),
                               Reading::maybe(MetricId::GpuPower, power),
                               Reading::maybe(MetricId::GpuVoltage, voltage("in0", "vddgfx")),
                               Reading::maybe(MetricId::GpuVoltageNorthbridge, voltage("in1", "vddnb")),
                               Reading::maybeText(MetricId::GpuLink, std::move(link)),
                               Reading::maybeText(MetricId::GpuBios, cleanText(readLine(device + "/vbios_version"), 64)),
                           }});
            appendIdentity(out.back().readings, device);
            appendLinks(out.back().readings, pcieLinks(device));
        }
        return out;
    }

private:
    const std::string& name(const std::string& card, const std::string& device)
    {
        std::string& known = names_[card];
        if (known.empty())
            known = readName(device);
        return known;
    }

    [[nodiscard]] std::string readName(const std::string& device) const
    {
        const std::string vendor = readLine(device + "/vendor"), model = readLine(device + "/device");
        if (vendor == kAmd) {
            const auto processor = readFile(paths_.proc + "/cpuinfo", kLargeFileLimit);
            std::string sold = amdGraphicsName(paths_.amdNames, model, readLine(device + "/revision"), processor ? *processor : "");
            if (!sold.empty())
                return sold;
        }
        // "GA104 [GeForce RTX 3070]": the first is the maker's word for the chip, the second is on the box.
        std::string name = pciName(paths_.pciIds, vendor, model);
        const std::size_t open = name.find('['), close = name.rfind(']');
        if (open != std::string::npos && close != std::string::npos && close > open + 1)
            return name.substr(open + 1, close - open - 1);
        return name;
    }

    SystemPaths paths_;
    std::string sys_;
    std::map<std::string, std::string> names_;
};

}  // namespace

std::unique_ptr<Collector> makeGpuCollector(const SystemPaths& paths) { return std::make_unique<GpuCollector>(paths); }

}  // namespace argussweep
