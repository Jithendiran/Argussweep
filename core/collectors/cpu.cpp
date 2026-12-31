#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/collectors/collectors.h"
#include "core/collectors/common.h"
#include "core/collectors/cpu_times.h"

#include <algorithm>
#include <array>
#include <map>
#include <set>

namespace argussweep {
namespace {

class CpuCollector final : public Collector {
public:
    explicit CpuCollector(const SystemPaths& paths) : proc_(paths.proc), sys_(paths.sys) {}
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Cpu; }
    [[nodiscard]] std::vector<Device> collect(double nowSeconds) override;

private:
    void readIdentity();
    void readCaches();
    void appendConfiguration(std::vector<Reading>& readings, const std::string& cpu) const;
    void appendHardware(std::vector<Reading>& readings) const;
    [[nodiscard]] std::optional<double> temperature() const;
    [[nodiscard]] std::optional<double> frequency(const std::string& cpu, const char* file) const
    {
        return readScaled(sys_ + "/devices/system/cpu/" + cpu + "/cpufreq/" + file, 1000.0);  // kHz
    }

    std::string proc_, sys_;
    std::string model_;
    // What /proc/cpuinfo says about the first processor thread, by the names it uses.
    std::map<std::string, std::string, std::less<>> facts_;
    std::size_t cores_ = 0, packages_ = 0;
    std::array<std::string, 4> caches_;  // L1 data, L1 instructions, L2, L3
    std::map<std::string, CpuTicks, std::less<>> before_;
    double beforeTime_ = 0;
};

void CpuCollector::readIdentity()
{
    const ReadResult text = readFile(proc_ + "/cpuinfo", kLargeFileLimit);
    if (!text)
        return;
    std::set<std::pair<std::string, std::string>> cores;
    std::set<std::string> packages;
    std::string package;
    std::string_view rest(*text);
    while (!rest.empty()) {
        std::string_view line = nextLine(rest);
        const std::size_t colon = line.find(':');
        if (colon == std::string_view::npos)
            continue;
        const std::string_view key = trim(line.substr(0, colon)), value = trim(line.substr(colon + 1));
        if (!value.empty())
            facts_.try_emplace(std::string(key), value);
        if (key == "model name" && model_.empty())
            model_ = cleanText(value, 128);
        else if (key == "physical id" && !value.empty()) {
            package = value;
            packages.insert(package);
        } else if (key == "core id")
            cores.emplace(package, value);
    }
    cores_ = cores.size();
    packages_ = packages.size();
    if (model_.empty())
        model_ = "Processor";
}

// Every cache once, however many threads share it: "6 × 32 KiB".
void CpuCollector::readCaches()
{
    std::array<std::map<std::uint64_t, std::set<std::string>>, 4> found;  // size in KiB -> who shares each one
    const std::string base = sys_ + "/devices/system/cpu/";
    for (const std::string& cpu : listFolder(base)) {
        if (!cpu.starts_with("cpu") || !parseNumber<unsigned>(std::string_view(cpu).substr(3)))
            continue;
        const std::string caches = base + cpu + "/cache/";
        for (const std::string& index : listFolder(caches)) {
            const std::string folder = caches + index + "/";
            const std::string level = readLine(folder + "level"), type = readLine(folder + "type"), size = readLine(folder + "size");
            const std::size_t place = level == "1" ? (type == "Instruction" ? 1U : 0U) : level == "2" ? 2U : level == "3" ? 3U : found.size();
            if (place >= found.size() || !size.ends_with('K'))
                continue;
            if (const auto kib = parseNumber<std::uint64_t>(std::string_view(size).substr(0, size.size() - 1)))
                found[place][*kib].insert(readLine(folder + "shared_cpu_list"));
        }
    }
    for (std::size_t i = 0; i < found.size(); ++i)
        for (const auto& [kib, sharers] : found[i]) {
            const std::string size = kib >= 1024 && kib % 1024 == 0 ? std::to_string(kib / 1024) + " MiB" : std::to_string(kib) + " KiB";
            caches_[i] += (caches_[i].empty() ? "" : " · ") + (sharers.size() > 1 ? std::to_string(sharers.size()) + " × " + size : size);
        }
}

// How Linux chooses the speed. The same for all threads on almost every computer: that of the first one is shown.
void CpuCollector::appendConfiguration(std::vector<Reading>& readings, const std::string& cpu) const
{
    const std::string base = sys_ + "/devices/system/cpu/";
    const auto word = [&](MetricId metric, const char* file) {
        readings.push_back(Reading::maybeText(metric, cleanText(readLine(base + cpu + "/cpufreq/" + file), 64)));
    };
    word(MetricId::CpuFrequencyDriver, "scaling_driver");
    word(MetricId::CpuGovernor, "scaling_governor");
    word(MetricId::CpuEnergyPreference, "energy_performance_preference");
    readings.push_back(Reading::maybe(MetricId::CpuFrequencyLimitLow, frequency(cpu, "scaling_min_freq")));
    readings.push_back(Reading::maybe(MetricId::CpuFrequencyLimitHigh, frequency(cpu, "scaling_max_freq")));
    // Two drivers, two files with opposite meaning.
    auto boost = readUnsigned(base + "cpufreq/boost");
    if (const auto forbidden = readUnsigned(base + "intel_pstate/no_turbo"); !boost && forbidden)
        boost = *forbidden == 0 ? 1 : 0;
    readings.push_back(Reading::maybeText(MetricId::CpuBoost, !boost ? "" : *boost != 0 ? "On" : "Off"));
    readings.push_back(Reading::maybe(MetricId::CpuFrequencyMin, frequency(cpu, "cpuinfo_min_freq")));
}

// What the processor is. Never changes while the computer runs.
void CpuCollector::appendHardware(std::vector<Reading>& readings) const
{
    const auto fact = [&](std::string_view key) {
        const auto found = facts_.find(key);
        return found == facts_.end() ? std::string() : cleanText(found->second, kSmallFileLimit);
    };
    const auto number = [&](MetricId metric, std::string_view key) {
        readings.push_back(Reading::maybe(metric, parseNumber<unsigned>(fact(key))));
    };
    const std::string vendor = fact("vendor_id");
    readings.push_back(Reading::maybeText(MetricId::CpuVendor, vendor == "AuthenticAMD" ? "AMD" : vendor == "GenuineIntel" ? "Intel" : vendor));
    readings.push_back(Reading::maybeText(MetricId::CpuArchitecture, readLine(proc_ + "/sys/kernel/arch")));
    number(MetricId::CpuFamily, "cpu family");
    number(MetricId::CpuModelNumber, "model");
    number(MetricId::CpuStepping, "stepping");
    readings.push_back(Reading::maybeText(MetricId::CpuMicrocode, fact("microcode")));
    const std::string flags = " " + fact("flags") + " ";
    readings.push_back(Reading::maybeText(MetricId::CpuVirtualization, flags == "  " ? "" : flags.contains(" svm ") ? "AMD-V" : flags.contains(" vmx ") ? "Intel VT-x" : "None"));
}

std::optional<double> CpuCollector::temperature() const
{
    constexpr std::array<std::string_view, 4> kDrivers{"k10temp", "zenpower", "coretemp", "cpu_thermal"};
    const std::string base = sys_ + "/class/hwmon/";
    for (const std::string& name : listFolder(base))
        if (std::ranges::contains(kDrivers, std::string_view(readLine(base + name + "/name"))))
            return readScaled(base + name + "/temp1_input", kMilli);
    return std::nullopt;
}

std::vector<Device> CpuCollector::collect(double nowSeconds)
{
    if (model_.empty()) {
        readIdentity();
        readCaches();
    }
    const ReadResult text = readFile(proc_ + "/stat", kLargeFileLimit);
    if (!text)
        return {};
    const bool fresh = nowSeconds - beforeTime_ <= kMaxRateGapSeconds;
    beforeTime_ = nowSeconds;

    std::vector<Device> threads;
    Device whole{"cpu", "cpu", "", model_, {}};
    double fastest = 0, limit = 0;
    std::string_view rest(*text);
    while (rest.starts_with("cpu")) {
        std::string_view line = nextLine(rest);
        const std::string name(nextWord(line));
        const auto ticks = parseCpuTicks(line);
        if (!ticks)
            continue;
        const auto before = before_.find(name);
        const auto shares = fresh && before != before_.end() ? sharesBetween(before->second, *ticks) : std::nullopt;
        before_[name] = *ticks;
        const auto share = [&](MetricId metric, auto part) { return shareReading(metric, shares, part); };
        if (name == "cpu") {
            whole.readings = {
                share(MetricId::CpuUsage, &CpuShares::busy),
                share(MetricId::CpuUserUsage, &CpuShares::user),
                share(MetricId::CpuKernelUsage, &CpuShares::kernel),
                share(MetricId::CpuInterrupts, &CpuShares::interrupts),
                share(MetricId::CpuIoWait, &CpuShares::ioWait),
            };
            continue;
        }
        const auto speed = frequency(name, "scaling_cur_freq");
        fastest = std::max(fastest, speed.value_or(0));
        limit = std::max(limit, frequency(name, "cpuinfo_max_freq").value_or(0));
        threads.push_back({"cpu:" + name.substr(3), "cpu-thread", "cpu", "Thread " + name.substr(3),
                           {share(MetricId::CpuUsage, &CpuShares::busy), Reading::maybe(MetricId::CpuFrequency, speed)}});
    }

    std::string load = readLine(proc_ + "/loadavg");
    std::string_view loadRest(load);
    std::string loadText(nextWord(loadRest));
    for (int i = 0; i < 2; ++i)
        loadText.append(" · ").append(nextWord(loadRest));
    const std::string uptimeLine = readLine(proc_ + "/uptime");
    std::string_view uptime(uptimeLine);

    const auto positive = [](double value) { return value > 0 ? std::optional(value) : std::nullopt; };
    for (Reading& reading : std::vector<Reading>{
             Reading::maybe(MetricId::CpuFrequency, positive(fastest)),
             Reading::maybe(MetricId::CpuFrequencyMax, positive(limit)),
             Reading::maybe(MetricId::CpuTemperature, temperature()),
             Reading::missing(MetricId::CpuPower, Status::NeedsAdmin),
             Reading::text(MetricId::LoadAverage, std::move(loadText)),
             Reading::maybe(MetricId::Uptime, parseDecimal(nextWord(uptime))),
             Reading::maybe(MetricId::CpuCores, positive(static_cast<double>(cores_))),
             Reading::maybe(MetricId::CpuSockets, positive(static_cast<double>(packages_))),
             Reading::number(MetricId::CpuThreads, static_cast<double>(threads.size())),
             Reading::maybe(MetricId::PressureCpu, pressurePercent(proc_ + "/pressure/cpu")),
             Reading::maybe(MetricId::PressureMemory, pressurePercent(proc_ + "/pressure/memory")),
             Reading::maybe(MetricId::PressureIo, pressurePercent(proc_ + "/pressure/io")),
         })
        whole.readings.push_back(std::move(reading));
    if (!threads.empty())
        appendConfiguration(whole.readings, "cpu" + threads.front().id.substr(4));
    appendHardware(whole.readings);
    constexpr std::array kCacheMetrics{MetricId::CpuCacheL1Data, MetricId::CpuCacheL1Code, MetricId::CpuCacheL2, MetricId::CpuCacheL3};
    for (std::size_t i = 0; i < kCacheMetrics.size(); ++i)
        whole.readings.push_back(Reading::maybeText(kCacheMetrics[i], caches_[i]));

    threads.insert(threads.begin(), std::move(whole));
    return threads;
}

}  // namespace

std::unique_ptr<Collector> makeCpuCollector(const SystemPaths& paths) { return std::make_unique<CpuCollector>(paths); }

}  // namespace argussweep
