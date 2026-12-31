#include "core/process/handle.h"

#include "core/base/file.h"
#include "core/base/parse.h"

#include <array>
#include <cerrno>
#include <fcntl.h>

namespace argussweep {
namespace {

constexpr unsigned kKernelThreadFlag = 0x0020'0000;  // PF_KTHREAD in the kernel's sched.h

// Positions after the name, counted from the state (field 3 in `man proc_pid_stat`).
enum StatField : std::size_t {
    kState = 0, kParent = 1, kFlags = 6, kMinorFaults = 7, kMajorFaults = 9, kUserTicks = 11, kSystemTicks = 12,
    kNice = 16, kThreads = 17, kStart = 19, kResident = 21, kLastCpu = 36, kFieldCount = 37
};

}  // namespace

ProcessError processErrorFromErrno(int error) noexcept
{
    switch (error) {
    case ENOENT:
    case ESRCH: return ProcessError::Gone;
    case EPERM:
    case EACCES: return ProcessError::NeedsAdmin;
    case EINVAL: return ProcessError::InvalidArgument;
    default: return ProcessError::Failed;
    }
}

bool ProcessStat::isKernelThread() const noexcept { return (flags & kKernelThreadFlag) != 0; }

std::string_view stateName(char state) noexcept
{
    switch (state) {
    case 'R': return "Running";
    case 'S': return "Sleeping";
    case 'D': return "Waiting for a device";
    case 'T': return "Paused";
    case 't': return "Stopped by a debugger";
    case 'I': return "Idle";
    case 'Z': return "Ended, waiting for its parent";
    case 'X': return "Ended";
    default: return "Unknown";
    }
}

std::optional<ProcessStat> parseProcessStat(std::string_view text) noexcept
{
    const std::size_t open = text.find('('), close = text.rfind(')');
    if (open == std::string_view::npos || close == std::string_view::npos || close < open)
        return std::nullopt;
    std::array<std::string_view, kFieldCount> fields{};
    std::string_view rest = text.substr(close + 1);
    for (std::string_view& field : fields)
        field = nextWord(rest);
    if (fields.back().empty())
        return std::nullopt;

    const auto number = [&]<typename Number>(std::size_t field, Number fallback) {
        return parseNumber<Number>(fields[field]).value_or(fallback);
    };
    ProcessStat stat;
    stat.name = text.substr(open + 1, close - open - 1);
    stat.state = fields[kState].front();
    stat.parent = number(kParent, pid_t{0});
    stat.flags = number(kFlags, 0U);
    stat.minorFaults = number(kMinorFaults, std::uint64_t{0});
    stat.majorFaults = number(kMajorFaults, std::uint64_t{0});
    stat.cpuTicks = number(kUserTicks, std::uint64_t{0}) + number(kSystemTicks, std::uint64_t{0});
    stat.nice = number(kNice, 0);
    stat.threads = number(kThreads, 0U);
    stat.residentPages = number(kResident, std::uint64_t{0});
    stat.lastCpu = number(kLastCpu, 0);
    const auto start = parseNumber<std::uint64_t>(fields[kStart]);
    if (!start)
        return std::nullopt;
    stat.startTicks = *start;
    return stat;
}

std::expected<ProcessHandle, ProcessError> ProcessHandle::open(const std::string& proc, const ProcessKey& key)
{
    if (key.pid <= 0)
        return std::unexpected(ProcessError::InvalidArgument);
    const std::string folder = proc + "/" + std::to_string(key.pid);
    UniqueFd dir(::open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
    if (!dir)
        return std::unexpected(processErrorFromErrno(errno));
    const ReadResult text = readFile(dir.get(), "stat");
    if (!text)
        return std::unexpected(processErrorFromErrno(text.error()));
    const auto stat = parseProcessStat(*text);
    if (!stat)
        return std::unexpected(ProcessError::Failed);
    if (stat->startTicks != key.startTicks)
        return std::unexpected(ProcessError::Gone);  // the number now belongs to another process
    return ProcessHandle(std::move(dir), key, stat->isKernelThread());
}

}  // namespace argussweep
