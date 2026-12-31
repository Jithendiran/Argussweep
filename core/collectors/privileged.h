// Hardware facts only an administrator may read. Used by the helper, never by the user's service.
#pragma once
#include "core/base/rate.h"
#include "core/collector.h"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace argussweep {

class PrivilegedHardware {
public:
    explicit PrivilegedHardware(const SystemPaths& paths) : sys_(paths.sys) {}
    // Reads at most once a second and otherwise repeats the last answer. Anyone at the computer may ask, and power
    // measured finely enough tells what other programs are calculating (CVE-2020-8694).
    [[nodiscard]] std::vector<Device> read(double nowSeconds);

private:
    std::string sys_;
    std::vector<Device> last_;
    std::optional<double> lastTime_;
    std::map<std::string, CounterRate> energy_;
};

// The kinds of records that take the most of Linux' own memory, largest first. `slabinfo` is the text of /proc/slabinfo.
[[nodiscard]] std::vector<Device> largestKernelCaches(std::string_view slabinfo, double pageBytes);

}  // namespace argussweep
