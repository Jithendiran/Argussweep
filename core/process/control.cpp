#include "core/process/control.h"

#include "core/base/file.h"
#include "core/base/parse.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <string>
#include <sys/pidfd.h>
#include <sys/resource.h>
#include <unistd.h>

namespace argussweep {
namespace {

constexpr std::array<std::string_view, 6> kActionNames{"quit", "force-quit", "pause", "resume", "set-priority", "set-threads"};
constexpr int kLowestNice = 19, kHighestNice = -20;
constexpr pid_t kSystemManager = 1;

using Result = std::expected<void, ProcessError>;

// A failed system call as the result of an action.
Result fromErrno(int error) { return std::unexpected(processErrorFromErrno(error)); }

// Sends a signal to exactly the process the open file stands for, even when its number was given to another.
Result sendSignal(int processFd, int signal)
{
    return ::pidfd_send_signal(processFd, signal, nullptr, 0) == 0 ? Result{} : fromErrno(errno);
}

// Priority and allowed processors belong to each thread, so they are set for all of them.
template <typename Change>
Result forEveryThread(const ProcessHandle& process, int processFd, Change change)
{
    int firstError = 0;
    const int listError = forEachEntry(process.dir(), "task", [&](const char* name) {
        const auto thread = parseNumber<pid_t>(name);
        // These calls take a number, not a handle, and the number of a thread that ends can go to another program. So right
        // before each call: the process still exists, and this thread is still one of its own. (Linux gives numbers out in
        // turn, so one comes back only after millions of others: not in the moment between this check and the call.)
        if (!thread || !sendSignal(processFd, 0).has_value() || ::faccessat(process.dir(), ("task/" + std::string(name)).c_str(), F_OK, 0) != 0)
            return true;
        if (change(*thread) != 0 && errno != ESRCH && firstError == 0)
            firstError = errno;
        return true;
    });
    if (listError != 0)
        return fromErrno(listError);
    return firstError == 0 ? Result{} : fromErrno(firstError);
}

}  // namespace

std::optional<ProcessAction> processActionFromName(std::string_view name) noexcept
{
    const auto found = std::ranges::find(kActionNames, name);
    if (found == kActionNames.end())
        return std::nullopt;
    return static_cast<ProcessAction>(found - kActionNames.begin());
}

std::optional<cpu_set_t> parseCpuList(std::string_view text) noexcept
{
    cpu_set_t set;
    CPU_ZERO(&set);
    if (text.empty())
        return std::nullopt;
    while (!text.empty()) {
        const std::string_view part = text.substr(0, text.find(','));
        text.remove_prefix(std::min(text.size(), part.size() + 1));
        const std::size_t dash = part.find('-');
        const auto first = parseNumber<unsigned>(part.substr(0, dash));
        const auto last = dash == std::string_view::npos ? first : parseNumber<unsigned>(part.substr(dash + 1));
        if (!first || !last || *first > *last || *last >= CPU_SETSIZE)
            return std::nullopt;
        for (unsigned cpu = *first; cpu <= *last; ++cpu)
            CPU_SET(cpu, &set);
    }
    return set;
}

Result controlProcess(const std::string& proc, const ProcessKey& key, ProcessAction action, std::string_view argument)
{
    // Ending the system manager stops the computer; that is not a monitor's job.
    if (key.pid <= kSystemManager)
        return std::unexpected(ProcessError::Refused);
    // First the handle, then the check of the start time: if the number changed owner in between, the handle
    // belongs to the ended process and the signal goes nowhere.
    const UniqueFd processFd(::pidfd_open(key.pid, 0));
    if (!processFd)
        return fromErrno(errno);
    const auto process = ProcessHandle::open(proc, key);
    if (!process)
        return std::unexpected(process.error());
    if (process->isKernelThread())
        return std::unexpected(ProcessError::Refused);

    switch (action) {
    case ProcessAction::Quit: return sendSignal(processFd.get(), SIGTERM);
    case ProcessAction::ForceQuit: return sendSignal(processFd.get(), SIGKILL);
    case ProcessAction::Pause: return sendSignal(processFd.get(), SIGSTOP);
    case ProcessAction::Resume: return sendSignal(processFd.get(), SIGCONT);
    case ProcessAction::SetPriority: {
        const auto nice = parseNumber<int>(argument);
        if (!nice || *nice < kHighestNice || *nice > kLowestNice)
            return std::unexpected(ProcessError::InvalidArgument);
        return forEveryThread(*process, processFd.get(),
                              [&](pid_t thread) { return ::setpriority(PRIO_PROCESS, static_cast<id_t>(thread), *nice); });
    }
    case ProcessAction::SetThreads: {
        const auto cpus = parseCpuList(argument);
        if (!cpus)
            return std::unexpected(ProcessError::InvalidArgument);
        return forEveryThread(*process, processFd.get(),
                              [&](pid_t thread) { return ::sched_setaffinity(thread, sizeof(cpu_set_t), &*cpus); });
    }
    }
    return std::unexpected(ProcessError::InvalidArgument);
}

}  // namespace argussweep
