#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/base/pci_names.h"
#include "core/collectors/collectors.h"
#include "core/collectors/common.h"
#include "core/collectors/link.h"

namespace argussweep {
namespace {

class NpuCollector final : public Collector {
public:
    explicit NpuCollector(const SystemPaths& paths) : sys_(paths.sys), pciIds_(paths.pciIds) {}
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Npu; }

    [[nodiscard]] std::vector<Device> collect(double) override
    {
        std::vector<Device> out;
        for (const std::string& accelerator : listFolder(sys_ + "/class/accel")) {
            // Only files that do not wake the accelerator up.
            const std::string device = sys_ + "/class/accel/" + accelerator + "/device";
            if (name_.empty())
                name_ = pciName(pciIds_, readLine(device + "/vendor"), readLine(device + "/device"));
            const std::string state = readLine(device + "/power/runtime_status");
            out.push_back({"npu:" + accelerator, "npu", "", name_,
                           {
                               Reading::maybeText(MetricId::NpuState, state == "suspended" ? "Asleep" : state == "active" ? "Awake" : state),
                               Reading::maybe(MetricId::NpuActiveTime, readScaled(device + "/power/runtime_active_time", kMilli)),
                               Reading::missing(MetricId::NpuUsage, Status::Unsupported),
                               Reading::maybeText(MetricId::NpuFirmware, cleanText(readLine(device + "/fw_version"), 64)),
                           }});
            appendIdentity(out.back().readings, device);
            appendLinks(out.back().readings, pcieLinks(device));
        }
        return out;
    }

private:
    std::string sys_, pciIds_, name_;
};

}  // namespace

std::unique_ptr<Collector> makeNpuCollector(const SystemPaths& paths) { return std::make_unique<NpuCollector>(paths); }

}  // namespace argussweep
