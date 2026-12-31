#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/collectors/collectors.h"
#include "core/collectors/common.h"

namespace argussweep {
namespace {

class PowerCollector final : public Collector {
public:
    explicit PowerCollector(const SystemPaths& paths) : sys_(paths.sys) {}
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Power; }

    [[nodiscard]] std::vector<Device> collect(double) override
    {
        std::vector<Device> out;
        for (const std::string& name : listFolder(sys_ + "/class/power_supply")) {
            const std::string folder = sys_ + "/class/power_supply/" + name;
            if (readLine(folder + "/type") != "Battery")
                continue;
            const std::string model = cleanText(readLine(folder + "/model_name"), 64);
            const std::string technology = cleanText(readLine(folder + "/technology"), 64);
            const std::string state = readLine(folder + "/status");
            // Batteries report energy (µWh) or charge (µAh); the share is the same with both.
            auto full = readScaled(folder + "/energy_full", 1.0), designed = readScaled(folder + "/energy_full_design", 1.0);
            if (!full || !designed) {
                full = readScaled(folder + "/charge_full", 1.0);
                designed = readScaled(folder + "/charge_full_design", 1.0);
            }
            auto power = readScaled(folder + "/power_now", kMicro);
            if (!power) {
                const auto current = readScaled(folder + "/current_now", kMicro), voltage = readScaled(folder + "/voltage_now", kMicro);
                if (current && voltage)
                    power = *current * *voltage;
            }
            // Mice, keyboards and headphones have scope "Device".
            const bool accessory = readLine(folder + "/scope") == "Device";
            out.push_back({"battery:" + name, accessory ? "battery-device" : "battery", "", model.empty() ? "Battery" : model,
                           {
                               Reading::maybe(MetricId::BatteryCharge, readUnsigned(folder + "/capacity")),
                               Reading::maybeText(MetricId::BatteryState, state),
                               Reading::maybe(MetricId::BatteryPower, power),
                               Reading::maybe(MetricId::BatteryHealth, percentOf(full, designed)),
                               Reading::maybe(MetricId::BatteryCycles, readUnsigned(folder + "/cycle_count")),
                               Reading::maybe(MetricId::BatteryVoltage, readScaled(folder + "/voltage_now", kMicro)),
                               Reading::maybeText(MetricId::DeviceMaker, cleanText(readLine(folder + "/manufacturer"), 64)),
                               Reading::maybeText(MetricId::BatteryTechnology, technology == "Unknown" ? "" : technology),
                           }});
        }
        return out;
    }

private:
    std::string sys_;
};

}  // namespace

std::unique_ptr<Collector> makePowerCollector(const SystemPaths& paths) { return std::make_unique<PowerCollector>(paths); }

}  // namespace argussweep
