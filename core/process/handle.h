// Names one process so that a reused process ID can never be mistaken for it.
#pragma once
#include "core/base/unique_fd.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <sys/types.h>

namespace argussweep {

struct ProcessKey {
    pid_t pid = 0;
    std::uint64_t startTicks = 0;  // clock ticks after the computer started
    bool operator==(const ProcessKey&) const noexcept = default;
};

enum class ProcessError : std::uint8_t { Gone, NeedsAdmin, Refused, InvalidArgument, Failed };
// Why a system call about a process failed.
[[nodiscard]] ProcessError processErrorFromErrno(int error) noexcept;

// The fields of /proc/PID/stat that are used.
struct ProcessStat {
    std::string_view name;
    char state = '?';
    pid_t parent = 0;
    unsigned flags = 0;
    std::uint64_t minorFaults = 0, majorFaults = 0;
    std::uint64_t cpuTicks = 0;  // user + system
    int nice = 0;
    unsigned threads = 0;
    std::uint64_t startTicks = 0;
    std::uint64_t residentPages = 0;
    int lastCpu = 0;

    // Whether it is a part of Linux itself, not a program.
    [[nodiscard]] bool isKernelThread() const noexcept;
};
// The program chooses its own name, brackets and spaces included. `text` must outlive the result.
[[nodiscard]] std::optional<ProcessStat> parseProcessStat(std::string_view text) noexcept;
// What a process or thread is doing, for people: 'S' is "Sleeping".
[[nodiscard]] std::string_view stateName(char state) noexcept;

// An open /proc/PID folder. Once it is open, every read through dir() belongs to this very process
// and fails after it ends, even if the number is given to a new process.
class ProcessHandle {
public:
    // Opens the process, and only this one: an ID that now belongs to another process is "Gone".
    [[nodiscard]] static std::expected<ProcessHandle, ProcessError> open(const std::string& proc, const ProcessKey& key);
    [[nodiscard]] int dir() const noexcept { return dir_.get(); }
    [[nodiscard]] const ProcessKey& key() const noexcept { return key_; }
    [[nodiscard]] bool isKernelThread() const noexcept { return kernelThread_; }

private:
    ProcessHandle(UniqueFd dir, const ProcessKey& key, bool kernelThread) noexcept
        : dir_(std::move(dir)), key_(key), kernelThread_(kernelThread) {}
    UniqueFd dir_;
    ProcessKey key_;
    bool kernelThread_ = false;
};

}  // namespace argussweep
