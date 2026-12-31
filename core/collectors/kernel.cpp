// Linux itself: the processor time and the memory that belong to no program.
#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/base/rate.h"
#include "core/collectors/collectors.h"
#include "core/collectors/common.h"
#include "core/collectors/cpu_times.h"
#include "core/collectors/interrupts.h"

#include <algorithm>

namespace argussweep {
namespace {

class KernelCollector final : public Collector {
public:
    explicit KernelCollector(const SystemPaths& paths) : proc_(paths.proc) {}
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Kernel; }
    [[nodiscard]] std::vector<Device> collect(double nowSeconds) override;
    void rest() noexcept override { sources_.clear(); }

private:
    void readActivity(std::vector<Reading>& readings, double nowSeconds);
    void readMemory(std::vector<Reading>& readings) const;
    void readMemoryEvents(std::vector<Reading>& readings, double nowSeconds);

    std::string proc_;
    std::optional<CpuTicks> before_;
    double beforeTime_ = 0;
    CounterRate interrupts_, switches_, starts_, faults_, majorFaults_;
    InterruptSources sources_;
};

void KernelCollector::readActivity(std::vector<Reading>& readings, double nowSeconds)
{
    const ReadResult text = readFile(proc_ + "/stat", kLargeFileLimit);
    if (!text)
        return;
    std::string_view rest(*text);
    std::string_view first = nextLine(rest);
    (void)nextWord(first);  // "cpu": all processors together
    const auto now = parseCpuTicks(first);
    const bool fresh = nowSeconds - beforeTime_ <= kMaxRateGapSeconds;
    const auto shares = fresh && now && before_ ? sharesBetween(*before_, *now) : std::nullopt;
    before_ = now;
    beforeTime_ = nowSeconds;
    readings.push_back(shareReading(MetricId::KernelUsage, shares, &CpuShares::kernel));
    readings.push_back(shareReading(MetricId::KernelUsagePrograms, shares, &CpuShares::system));
    readings.push_back(shareReading(MetricId::KernelUsageDevices, shares, &CpuShares::interrupts));

    while (!rest.empty()) {
        std::string_view line = nextLine(rest);
        const std::string_view key = nextWord(line);
        const auto add = [&](MetricId metric, CounterRate& rate) {
            const auto total = parseNumber<std::uint64_t>(nextWord(line));
            readings.push_back(Reading::maybe(metric, total ? rate.update(*total, nowSeconds) : std::nullopt, total ? Status::Waiting : Status::Unsupported));
        };
        if (key == "intr")
            add(MetricId::KernelInterrupts, interrupts_);
        else if (key == "ctxt")
            add(MetricId::KernelSwitches, switches_);
        else if (key == "processes")
            add(MetricId::KernelStarts, starts_);
    }
}

void KernelCollector::readMemory(std::vector<Reading>& readings) const
{
    const ReadResult text = readFile(proc_ + "/meminfo");
    if (!text)
        return;
    const KernelMemory memory = kernelMemory(*text);
    const auto total = memoryField(*text, "MemTotal");
    readings.insert(readings.begin() + std::min<std::ptrdiff_t>(1, std::ssize(readings)), Reading::maybe(MetricId::KernelMemoryShare, percentOf(memory.total, total)));
    for (Reading& reading : std::vector<Reading>{
             Reading::maybe(MetricId::KernelMemory, memory.total),
             Reading::maybe(MetricId::KernelMemoryFreeable, memory.freeable),
             Reading::maybe(MetricId::KernelMemoryObjects, memory.objects),
             Reading::maybe(MetricId::KernelMemoryDrivers, memory.drivers),
             Reading::maybe(MetricId::KernelMemoryPageTables, memory.pageTables),
             Reading::maybe(MetricId::KernelMemoryStacks, memory.stacks),
             Reading::maybe(MetricId::KernelMemoryPerCpu, memory.perCpu),
         })
        readings.push_back(std::move(reading));
}

// How hard Linux has to work to find memory. Counted since the computer started.
void KernelCollector::readMemoryEvents(std::vector<Reading>& readings, double nowSeconds)
{
    const ReadResult text = readFile(proc_ + "/vmstat");
    if (!text)
        return;
    const auto rate = [&](MetricId metric, std::string_view key, CounterRate& counter) {
        const auto total = vmstatField(*text, key);
        readings.push_back(Reading::maybe(metric, total ? counter.update(*total, nowSeconds) : std::nullopt, total ? Status::Waiting : Status::Unsupported));
    };
    rate(MetricId::KernelFaults, "pgfault", faults_);
    rate(MetricId::KernelFaultsMajor, "pgmajfault", majorFaults_);
    // One line for each area of memory: allocstall_normal, allocstall_movable ...
    std::optional<std::uint64_t> stalls;
    std::string_view rest(*text);
    while (!rest.empty()) {
        std::string_view line = nextLine(rest);
        if (nextWord(line).starts_with("allocstall"))
            stalls = stalls.value_or(0) + parseNumber<std::uint64_t>(nextWord(line)).value_or(0);
    }
    readings.push_back(Reading::maybe(MetricId::KernelStalls, stalls));
    readings.push_back(Reading::maybe(MetricId::KernelOomKills, vmstatField(*text, "oom_kill")));
}

std::vector<Device> KernelCollector::collect(double nowSeconds)
{
    Device kernel{"kernel", "kernel", "", "Linux " + readLine(proc_ + "/sys/kernel/osrelease"), {}};
    readActivity(kernel.readings, nowSeconds);
    readMemory(kernel.readings);
    if (kernel.readings.empty())
        return {};
    const std::string files = readLine(proc_ + "/sys/fs/file-nr");
    std::string_view open(files);
    kernel.readings.push_back(Reading::maybe(MetricId::KernelOpenFiles, parseNumber<std::uint64_t>(nextWord(open))));
    if (const ReadResult modules = readFile(proc_ + "/modules", kLargeFileLimit))
        kernel.readings.push_back(Reading::number(MetricId::KernelModules, static_cast<double>(std::ranges::count(*modules, '\n'))));
    readMemoryEvents(kernel.readings, nowSeconds);
    std::vector<Device> out;
    if (const ReadResult text = readFile(proc_ + "/interrupts", kLargeFileLimit))
        out = sources_.update(*text, nowSeconds);
    out.insert(out.begin(), std::move(kernel));
    return out;
}

}  // namespace

std::unique_ptr<Collector> makeKernelCollector(const SystemPaths& paths) { return std::make_unique<KernelCollector>(paths); }

}  // namespace argussweep
