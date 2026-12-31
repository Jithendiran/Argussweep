#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/base/rate.h"
#include "core/collectors/collectors.h"
#include "core/collectors/common.h"

#include <algorithm>
#include <unistd.h>
#include <utility>

namespace argussweep {
namespace {

class MemoryCollector final : public Collector {
public:
    explicit MemoryCollector(const SystemPaths& paths) : proc_(paths.proc), udev_(paths.udev) {}
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Memory; }

    [[nodiscard]] std::vector<Device> collect(double nowSeconds) override
    {
        const ReadResult text = readFile(proc_ + "/meminfo");
        if (!text)
            return {};
        const auto field = [&](std::string_view key) { return memoryField(*text, key); };
        const auto difference = [](std::optional<double> a, std::optional<double> b) {
            return a && b ? std::optional(std::max(0.0, *a - *b)) : std::nullopt;
        };
        const auto total = field("MemTotal"), available = field("MemAvailable");
        const auto used = difference(total, available);
        // These five parts add up to all memory. Linux counts shared memory and RAM drives as cache, though it cannot drop them.
        const auto unused = field("MemFree"), shared = field("Shmem"), kernel = kernelMemory(*text).total;
        auto files = difference(field("Cached"), shared);
        if (files)
            *files += field("Buffers").value_or(0);
        const auto apps = unused && shared && kernel && files ? difference(total, *unused + *shared + *kernel + *files) : std::nullopt;
        const auto swapTotal = field("SwapTotal"), swapUsed = difference(swapTotal, field("SwapFree"));

        std::vector<Device> out;
        out.push_back({"memory", "memory", "", "Memory",
                       {
                           Reading::maybe(MetricId::MemoryUsage, percentOf(used, total)),
                           Reading::maybe(MetricId::MemoryUsed, used),
                           Reading::maybe(MetricId::MemoryTotal, total),
                           Reading::maybe(MetricId::MemoryAvailable, available),
                           Reading::maybe(MetricId::MemoryApps, apps),
                           Reading::maybe(MetricId::MemoryKernel, kernel),
                           Reading::maybe(MetricId::MemoryShared, shared),
                           Reading::maybe(MetricId::MemoryCached, files),
                           Reading::maybe(MetricId::MemoryUnused, unused),
                           Reading::maybe(MetricId::MemoryDirty, field("Dirty")),
                           Reading::maybe(MetricId::MemoryWriteback, field("Writeback")),
                           Reading::maybe(MetricId::PressureMemory, pressurePercent(proc_ + "/pressure/memory")),
                       }});
        const auto [swapIn, swapOut] = swapRates(nowSeconds);
        if (swapTotal.value_or(0) > 0)
            out.push_back({"swap", "swap", "", "Swap",
                           {
                               Reading::maybe(MetricId::SwapUsage, percentOf(swapUsed, swapTotal)),
                               Reading::maybe(MetricId::SwapUsed, swapUsed),
                               Reading::maybe(MetricId::SwapTotal, swapTotal),
                               Reading::maybe(MetricId::SwapInRate, swapIn, Status::Waiting),
                               Reading::maybe(MetricId::SwapOutRate, swapOut, Status::Waiting),
                           }});
        // What is in the slots does not change while the computer runs: read once.
        if (modules_.empty())
            if (const ReadResult database = readFile(udev_ + "/+dmi:id"))
                modules_ = memoryModules(*database);
        out.insert(out.end(), modules_.begin(), modules_.end());
        return out;
    }

    void rest() noexcept override { modules_.clear(); }

private:
    // Bytes per second coming back from swap, and going to it. /proc/vmstat counts pages.
    std::pair<std::optional<double>, std::optional<double>> swapRates(double nowSeconds)
    {
        const ReadResult text = readFile(proc_ + "/vmstat");
        const auto rate = [&](std::string_view key, CounterRate& counter) {
            const auto pages = text ? vmstatField(*text, key) : std::nullopt;
            return pages ? counter.update(*pages * pageBytes_, nowSeconds) : std::nullopt;
        };
        return {rate("pswpin", in_), rate("pswpout", out_)};
    }

    const std::uint64_t pageBytes_ = static_cast<std::uint64_t>(std::max(1L, ::sysconf(_SC_PAGESIZE)));
    CounterRate in_, out_;
    std::string proc_, udev_;
    std::vector<Device> modules_;
};

}  // namespace

std::unique_ptr<Collector> makeMemoryCollector(const SystemPaths& paths) { return std::make_unique<MemoryCollector>(paths); }

}  // namespace argussweep
