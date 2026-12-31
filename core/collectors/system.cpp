// What Linux this is: how it was built and started, how it protects itself, and its loaded modules.
#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/collectors/collectors.h"
#include "core/collectors/common.h"

#include <algorithm>
#include <array>

namespace argussweep {
namespace {

// "#1 SMP PREEMPT_DYNAMIC Fri ..." says how the kernel was built.
std::string preemption(std::string_view build)
{
    struct Kind {
        std::string_view word, meaning;
    };
    constexpr std::array kKinds{Kind{"PREEMPT_RT", "Real-time"}, Kind{"PREEMPT_DYNAMIC", "Chosen when Linux starts"},
                                Kind{"PREEMPT_LAZY", "Lazy"}, Kind{"PREEMPT", "Full"}};
    if (build.empty())
        return {};
    while (!build.empty()) {
        const std::string_view word = nextWord(build);
        for (const Kind& kind : kKinds)
            if (word == kind.word)
                return std::string(kind.meaning) + " (" + std::string(kind.word) + ")";
    }
    return "None or voluntary";
}

// The marks of /proc/sys/kernel/tainted that people meet, in words. Documentation/admin-guide/tainted-kernels.rst
std::string taintText(std::uint64_t marks)
{
    struct Mark {
        unsigned bit;
        std::string_view meaning;
    };
    constexpr std::array kMarks{
        Mark{0, "module with a closed license"}, Mark{1, "module loaded by force"},   Mark{3, "module removed by force"},
        Mark{4, "hardware error"},               Mark{5, "damaged memory page"},      Mark{7, "serious error (oops)"},
        Mark{9, "warning"},                      Mark{10, "driver under development"}, Mark{12, "module from outside Linux"},
        Mark{13, "unsigned module"},             Mark{14, "task hung"},               Mark{15, "live patch"},
    };
    if (marks == 0)
        return "None";
    std::string out;
    for (const Mark& mark : kMarks)
        if ((marks >> mark.bit & 1U) != 0) {
            out.append(out.empty() ? "" : ", ").append(mark.meaning);
            marks &= ~(1ULL << mark.bit);
        }
    if (marks != 0)
        out.append(out.empty() ? "" : ", ").append("other marks");
    out.front() = static_cast<char>(out.front() - 'a' + 'A');  // every meaning starts with a small letter
    return out;
}

// The options Linux was started with. What tells the drives of this computer from others is replaced by "…".
std::string startOptions(std::string_view line)
{
    constexpr std::array<std::string_view, 6> kNames{"root", "resume", "cryptdevice", "rootflags", "BOOT_IMAGE", "nfsroot"};
    std::string out;
    while (!line.empty()) {
        const std::string_view option = nextWord(line);
        if (option.empty())
            break;
        const std::size_t equals = option.find('=');
        const std::string_view name = option.substr(0, equals);
        const bool hidden = equals != std::string_view::npos && (std::ranges::contains(kNames, name) || name.starts_with("rd.luks") || name.starts_with("luks"));
        out.append(out.empty() ? "" : " ").append(hidden ? std::string(name) + "=…" : std::string(option));
    }
    return out;
}

class SystemCollector final : public Collector {
public:
    explicit SystemCollector(const SystemPaths& paths) : proc_(paths.proc), sys_(paths.sys) {}
    [[nodiscard]] Topic topic() const noexcept override { return Topic::System; }

    [[nodiscard]] std::vector<Device> collect(double) override
    {
        std::vector<Device> out;
        const std::string release = kernelLine("osrelease");
        if (!release.empty())
            out.push_back({"linux", "linux", "", "Linux " + release, readings(release)});
        appendModules(out);
        return out;
    }

private:
    // One line of /proc/sys/kernel, ready to show.
    [[nodiscard]] std::string kernelLine(const char* file) const { return cleanText(readLine(proc_ + "/sys/kernel/" + file), kMaxTextLength); }

    [[nodiscard]] std::vector<Reading> readings(const std::string& release) const
    {
        const std::string build = kernelLine("version"), extension = readLine(sys_ + "/kernel/sched_ext/root/ops");
        const auto hidden = readUnsigned(proc_ + "/sys/kernel/dmesg_restrict"), marks = readUnsigned(proc_ + "/sys/kernel/tainted");
        const std::string security = sys_ + "/kernel/security/";
        return {
            Reading::text(MetricId::LinuxRelease, release),
            Reading::maybeText(MetricId::LinuxBuild, build),
            Reading::maybeText(MetricId::CpuArchitecture, kernelLine("arch")),
            Reading::maybeText(MetricId::LinuxPreemption, preemption(build)),
            Reading::maybeText(MetricId::LinuxClock, cleanText(readLine(sys_ + "/devices/system/clocksource/clocksource0/current_clocksource"), 64)),
            Reading::text(MetricId::LinuxScheduler, extension.empty() ? "Linux's own" : "Extension: " + cleanText(extension, 64)),
            Reading::maybeText(MetricId::LinuxHugePages, chosenWord(readLine(sys_ + "/kernel/mm/transparent_hugepage/enabled"))),
            Reading::maybe(MetricId::LinuxSwappiness, readUnsigned(proc_ + "/sys/vm/swappiness")),
            Reading::maybeText(MetricId::LinuxOptions, cleanText(startOptions(readLine(proc_ + "/cmdline")), kMaxTextLength)),
            Reading::maybeText(MetricId::LinuxProtection, cleanText(readLine(security + "lsm"), 256)),
            Reading::maybeText(MetricId::LinuxLockdown, chosenWord(readLine(security + "lockdown"))),
            Reading::maybeText(MetricId::LinuxLogLimit, !hidden ? "" : *hidden != 0 ? "Administrators only" : "Everyone"),
            Reading::maybeText(MetricId::LinuxTaint, marks ? taintText(*marks) : ""),
            Reading::maybe(MetricId::LinuxThreadsMax, readUnsigned(proc_ + "/sys/kernel/threads-max")),
            Reading::maybe(MetricId::LinuxPidMax, readUnsigned(proc_ + "/sys/kernel/pid_max")),
        };
    }

    // "snd 155648 12 snd_pcm,snd_timer, Live 0x0": name, bytes, users, who needs it ("-": nobody).
    void appendModules(std::vector<Device>& out) const
    {
        const ReadResult text = readFile(proc_ + "/modules", kLargeFileLimit);
        std::string_view rest = text ? std::string_view(*text) : std::string_view();
        while (!rest.empty()) {
            std::string_view line = nextLine(rest);
            const std::string_view name = nextWord(line);
            const auto bytes = parseNumber<std::uint64_t>(nextWord(line)), users = parseNumber<std::uint64_t>(nextWord(line));
            if (name.empty() || !bytes || !users)
                continue;
            std::string needed;
            for (const char c : nextWord(line))
                needed.append(c == ',' ? ", " : std::string(1, c));
            while (needed.ends_with(' ') || needed.ends_with(','))
                needed.pop_back();
            out.push_back({"module:" + std::string(name), "kernel-module", "", cleanText(name, 128),
                           {
                               Reading::number(MetricId::ModuleBytes, static_cast<double>(*bytes)),
                               Reading::number(MetricId::ModuleUsers, static_cast<double>(*users)),
                               Reading::text(MetricId::ModuleNeededBy, needed == "-" ? "" : cleanText(needed, 1024)),
                           }});
        }
    }

    std::string proc_, sys_;
};

}  // namespace

std::unique_ptr<Collector> makeSystemCollector(const SystemPaths& paths) { return std::make_unique<SystemCollector>(paths); }

}  // namespace argussweep
