#include "core/process/memory_reads.h"

#include "core/base/file.h"
#include "core/base/parse.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <linux/perf_event.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace argussweep {
namespace {

constexpr double kLineBytes = 64;
constexpr rlim_t kFilesWanted = 16'384;

// AMD Zen 4. Data the processor asked for that came from RAM (event 0x44, near and far memory), and what was fetched ahead
// of time and was in no cache (event 0x72). Together the lines that leave RAM: the test memoryReadsAreExact() compares.
constexpr int kZen4Family = 25;
constexpr std::uint64_t kZen4Fills = 0x4844, kZen4FetchedAhead = 0x1f72;

// A number about the first processor thread. The names in this file are filled up with tabs before the colon.
int processorNumber(std::string_view cpuinfo, std::string_view key)
{
    while (!cpuinfo.empty()) {
        const std::string_view line = nextLine(cpuinfo);
        const std::size_t colon = line.find(':');
        if (colon != std::string_view::npos && line.substr(0, line.find('\t')) == key)
            return parseNumber<int>(line.substr(std::min(line.size(), colon + 2))).value_or(-1);
    }
    return -1;
}

// Whether a model number of family 25 is a Zen 4; the others are Zen 3.
bool isZen4(int model) { return (model >= 0x10 && model <= 0x1f) || (model >= 0x60 && model <= 0xaf); }

// Starts one counter for one thread and the threads it will start. Only what the program itself does is counted, not what
// Linux does for it: that is all a user may see.
int openCounter(pid_t thread, std::uint64_t code)
{
    perf_event_attr wanted{};
    wanted.size = sizeof wanted;
    wanted.type = PERF_TYPE_RAW;
    wanted.config = code;
    wanted.read_format = PERF_FORMAT_TOTAL_TIME_ENABLED | PERF_FORMAT_TOTAL_TIME_RUNNING;
    wanted.exclude_kernel = 1;
    wanted.exclude_hv = 1;
    wanted.inherit = 1;
    wanted.inherit_thread = 1;  // not the processes it starts: they are counted for themselves
    return static_cast<int>(::syscall(SYS_perf_event_open, &wanted, thread, -1, -1, PERF_FLAG_FD_CLOEXEC));
}

}  // namespace

std::optional<MemoryEvents> memoryEvents(std::string_view cpuinfo)
{
    if (cpuinfo.contains("AuthenticAMD") && processorNumber(cpuinfo, "cpu family") == kZen4Family && isZen4(processorNumber(cpuinfo, "model")))
        return MemoryEvents{{kZen4Fills, kZen4FetchedAhead}};
    return std::nullopt;
}

std::expected<MemoryReads, CountError> MemoryReads::open(const std::string& taskFolder, const MemoryEvents& events, std::size_t room)
{
    MemoryReads reads;
    // A thread that starts from now on belongs to the counters of the one that started it.
    for (const std::string& name : listFolder(taskFolder)) {
        const auto thread = parseNumber<pid_t>(name);
        if (!thread)
            continue;
        if (reads.counters_.size() + events.codes.size() > room)
            return std::unexpected(CountError::Unsupported);
        for (const std::uint64_t code : events.codes) {
            UniqueFd file(openCounter(*thread, code));
            if (!file) {
                if (errno == ESRCH)
                    break;  // this thread ended meanwhile
                return std::unexpected(errno == EACCES || errno == EPERM ? CountError::Denied : CountError::Unsupported);
            }
            reads.counters_.push_back({.file = std::move(file)});
        }
    }
    if (reads.counters_.empty())
        return std::unexpected(CountError::Ended);
    return reads;
}

std::uint64_t MemoryReads::bytes()
{
    for (Counter& counter : counters_) {
        std::array<std::uint64_t, 3> now{};  // events, time it should have counted, time it did
        if (::read(counter.file.get(), now.data(), sizeof now) != static_cast<ssize_t>(sizeof now))
            continue;
        const auto [events, wanted, counted] = now;
        // With more counters than the processor has, Linux lets them take turns: what was missed is worked out.
        if (counted > counter.counted && events >= counter.events) {
            const double share = static_cast<double>(wanted - counter.wanted) / static_cast<double>(counted - counter.counted);
            lines_ += static_cast<double>(events - counter.events) * std::max(1.0, share);
        }
        counter.events = events;
        counter.wanted = wanted;
        counter.counted = counted;
    }
    return static_cast<std::uint64_t>(lines_ * kLineBytes);
}

std::size_t allowManyFiles()
{
    rlimit files{};
    if (::getrlimit(RLIMIT_NOFILE, &files) != 0)
        return 0;
    if (files.rlim_cur < kFilesWanted) {
        files.rlim_cur = std::min(files.rlim_max, kFilesWanted);
        (void)::setrlimit(RLIMIT_NOFILE, &files);
        (void)::getrlimit(RLIMIT_NOFILE, &files);
    }
    return static_cast<std::size_t>(files.rlim_cur);
}

}  // namespace argussweep
