#include "core/process/details.h"

#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/process/app_id.h"

#include <algorithm>
#include <cerrno>
#include <unistd.h>

namespace argussweep {
namespace {

// Why a file of the process gave no reading.
Status statusFromErrno(int error) noexcept
{
    if (error == EACCES || error == EPERM)
        return Status::NeedsAdmin;
    return error == ENOENT ? Status::Unsupported : Status::Failed;
}

// Files with "Key: value" lines, and the ids of the readings that come from them.
struct KeyValueFile {
    const char* file;
    std::string_view idPrefix;
};
constexpr KeyValueFile kKeyValueFiles[] = {
    {"status", "process.status."}, {"smaps_rollup", "process.memory."}, {"io", "process.io."}};

struct TextFile {
    const char* file;
    MetricId metric;
};
constexpr TextFile kTextFiles[] = {{"cmdline", MetricId::ProcessCommand},
                                   {"wchan", MetricId::ProcessWait},
                                   {"loginuid", MetricId::ProcessLoginUser},
                                   {"attr/current", MetricId::ProcessSecurityLabel}};
constexpr TextFile kLinks[] = {
    {"exe", MetricId::ProcessProgram}, {"cwd", MetricId::ProcessFolder}, {"root", MetricId::ProcessRoot}};

// The value of a "Key: value" line, in the unit the catalogue names.
Reading fieldReading(const MetricInfo& info, std::string_view value)
{
    if (info.unit == Unit::Bytes)
        return Reading::maybe(info.metric, parseBytes(value), Status::Failed);
    if (info.unit == Unit::Count)
        return Reading::maybe(info.metric, parseNumber<std::uint64_t>(value), Status::Failed);
    if (info.metric == MetricId::StatusState && !value.empty())  // "S (sleeping)"
        return Reading::text(info.metric, std::string(stateName(value.front())));
    return Reading::text(info.metric, cleanText(value, kMaxTextLength));
}

// Every reading of the catalogue that comes from this file.
void appendKeyValueFile(const ProcessHandle& process, const KeyValueFile& source, std::vector<Reading>& out)
{
    const ReadResult text = readFile(process.dir(), source.file);
    for (const MetricInfo& info : metricCatalogue()) {
        if (!info.id.starts_with(source.idPrefix))
            continue;
        if (!text) {
            out.push_back(Reading::missing(info.metric, statusFromErrno(text.error())));
            continue;
        }
        const auto value = findField(*text, info.id.substr(source.idPrefix.size()));
        // Kernel threads have no memory lines, and older kernels have fewer lines.
        out.push_back(value ? fieldReading(info, *value) : Reading::missing(info.metric, Status::Unsupported));
    }
}

// What only /proc/PID/stat has: times, faults, priority and where it ran last.
void appendStat(const std::string& proc, const ProcessHandle& process, std::vector<Reading>& out)
{
    const ReadResult text = readFile(process.dir(), "stat");
    const auto stat = text ? parseProcessStat(*text) : std::nullopt;
    if (!stat)
        return;
    const double ticks = static_cast<double>(::sysconf(_SC_CLK_TCK));
    // starttime counts time asleep too, so it is compared with the clock that does the same.
    timespec now{};
    const bool haveClock = ::clock_gettime(CLOCK_BOOTTIME, &now) == 0 && proc == "/proc";
    if (haveClock)
        out.push_back(Reading::number(MetricId::ProcessStart,
                                      std::max(0.0, static_cast<double>(now.tv_sec) - static_cast<double>(stat->startTicks) / ticks)));
    out.push_back(Reading::number(MetricId::ProcessCpuTime, static_cast<double>(stat->cpuTicks) / ticks));
    out.push_back(Reading::number(MetricId::ProcessNice, stat->nice));
    out.push_back(Reading::number(MetricId::ProcessFaultsMinor, static_cast<double>(stat->minorFaults)));
    out.push_back(Reading::number(MetricId::ProcessFaultsMajor, static_cast<double>(stat->majorFaults)));
}

}  // namespace

std::vector<Reading> readProcessDetails(const std::string& proc, const ProcessHandle& process)
{
    std::vector<Reading> out;
    out.reserve(100);
    appendStat(proc, process, out);
    for (const TextFile& source : kTextFiles) {
        const ReadResult text = readFile(process.dir(), source.file);
        if (!text)
            out.push_back(Reading::missing(source.metric, statusFromErrno(text.error())));
        else if (text->empty() || (source.metric == MetricId::ProcessWait && *text == "0"))  // "0": not waiting, or hidden by the kernel
            out.push_back(Reading::missing(source.metric, Status::Unsupported));
        else
            out.push_back(Reading::text(source.metric, cleanText(*text, kMaxTextLength)));
    }
    for (const TextFile& source : kLinks) {
        const auto target = readLink(process.dir(), source.file);
        out.push_back(target ? Reading::text(source.metric, cleanText(*target, kMaxTextLength))
                             : Reading::missing(source.metric, statusFromErrno(errno)));
    }
    if (const ReadResult text = readFile(process.dir(), "cgroup"))
        out.push_back(Reading::text(MetricId::ProcessCgroup, cleanText(cgroupPath(*text), kMaxTextLength)));
    if (const ReadResult text = readFile(process.dir(), "oom_score"))
        out.push_back(Reading::maybe(MetricId::ProcessOomScore, parseNumber<unsigned>(trim(*text)), Status::Failed));
    std::size_t files = 0;
    const int filesError = forEachEntry(process.dir(), "fd", [&](const char*) { return ++files < kMaxProcesses; });
    out.push_back(filesError == 0 ? Reading::number(MetricId::ProcessOpenFiles, static_cast<double>(files))
                                  : Reading::missing(MetricId::ProcessOpenFiles, statusFromErrno(filesError)));
    for (const KeyValueFile& source : kKeyValueFiles)
        appendKeyValueFile(process, source, out);
    return out;
}

}  // namespace argussweep
