#include "core/process/lists.h"

#include "core/base/file.h"
#include "core/base/parse.h"

#include <algorithm>
#include <arpa/inet.h>
#include <array>
#include <unistd.h>
#include <unordered_set>
#include <utility>

namespace argussweep {
namespace {

constexpr std::array<std::string_view, 5> kListNames{"threads", "files", "connections", "environment", "limits"};
constexpr std::string_view kSocketPrefix = "socket:[";

using TableResult = std::expected<TextTable, ProcessError>;

// A failed system call as the result of a list.
std::unexpected<ProcessError> failed(int error) { return std::unexpected(processErrorFromErrno(error)); }

// Processor time in seconds with two decimals.
std::string ticksText(std::uint64_t ticks)
{
    const auto perSecond = static_cast<std::uint64_t>(::sysconf(_SC_CLK_TCK));
    const std::uint64_t hundredths = ticks * 100 / perSecond % 100;
    return std::to_string(ticks / perSecond) + (hundredths < 10 ? ".0" : ".") + std::to_string(hundredths) + " s";
}

// One row for each thread. Threads that end meanwhile are left out.
TableResult readThreads(const ProcessHandle& process)
{
    TextTable table{{"Thread ID", "Name", "State", "Processor time", "Last ran on", "Nice"}, {}, false};
    std::string text;
    const int error = forEachEntry(process.dir(), "task", [&](const char* id) {
        if (table.rows.size() == kMaxListRows) {
            table.cut = true;
            return false;
        }
        if (readInto(process.dir(), ("task/" + std::string(id) + "/stat").c_str(), text) != 0)
            return true;  // the thread ended
        if (const auto stat = parseProcessStat(text))
            table.rows.push_back({id, cleanText(stat->name, 64), std::string(stateName(stat->state)), ticksText(stat->cpuTicks),
                                  std::to_string(stat->lastCpu), std::to_string(stat->nice)});
        return true;
    });
    if (error != 0)
        return failed(error);
    return table;
}

// Files with a name come first, then devices, then what only exists inside Linux.
int placeOfOpened(std::string_view text) { return !text.starts_with('/') ? 2 : text.starts_with("/dev/") ? 1 : 0; }

// One row for each open file.
TableResult readFiles(const ProcessHandle& process)
{
    TextTable table{{"Number", "Opened"}, {}, false};
    const int error = forEachEntry(process.dir(), "fd", [&](const char* number) {
        if (table.rows.size() == kMaxListRows) {
            table.cut = true;
            return false;
        }
        if (const auto target = readLink(process.dir(), ("fd/" + std::string(number)).c_str()))
            table.rows.push_back({number, openedText(*target)});
        return true;
    });
    if (error != 0)
        return failed(error);
    std::ranges::sort(table.rows, {}, [](const auto& row) { return std::pair(placeOfOpened(row[1]), parseNumber<int>(row[0]).value_or(0)); });
    return table;
}

// The first column of /proc/net/tcp's "st"; UDP uses the same numbers.
std::string_view connectionState(std::string_view code)
{
    constexpr std::array<std::string_view, 12> kStates{"Unknown",    "Connected",  "Connecting", "Answering", "Closing", "Closing",
                                                       "Just closed", "Closed",    "Closing",    "Closing",   "Listening", "Closing"};
    const auto number = parseNumber<unsigned>(code, 16).value_or(0);
    return kStates[number < kStates.size() ? number : 0];
}

// One row for each network connection. Needs the open files of the process to know which are its own.
TableResult readConnections(const ProcessHandle& process)
{
    std::unordered_set<std::string> sockets;
    const int error = forEachEntry(process.dir(), "fd", [&](const char* number) {
        const auto target = readLink(process.dir(), ("fd/" + std::string(number)).c_str());
        if (target && target->starts_with(kSocketPrefix) && target->ends_with(']'))
            sockets.insert(target->substr(kSocketPrefix.size(), target->size() - kSocketPrefix.size() - 1));
        return sockets.size() < kMaxProcesses;
    });
    if (error != 0)
        return failed(error);

    TextTable table{{"Kind", "This computer", "Other end", "State"}, {}, false};
    // Through the process's own folder, so a container's own network is shown correctly.
    for (const char* kind : {"tcp", "tcp6", "udp", "udp6"}) {
        const ReadResult text = readFile(process.dir(), ("net/" + std::string(kind)).c_str(), kLargeFileLimit);
        if (!text)
            continue;
        std::string_view rest(*text);
        (void)nextLine(rest);  // heading
        while (!rest.empty() && !table.cut) {
            // sl local remote st queues timer retransmits uid timeout inode
            std::string_view line = nextLine(rest);
            std::array<std::string_view, 10> fields{};
            for (std::string_view& field : fields)
                field = nextWord(line);
            if (!sockets.contains(std::string(fields[9])))
                continue;
            if (table.rows.size() == kMaxListRows)
                table.cut = true;
            else
                table.rows.push_back({std::string(kind).starts_with("tcp") ? "TCP" : "UDP", socketAddress(fields[1]), socketAddress(fields[2]),
                                      std::string(connectionState(fields[3]))});
        }
    }
    return table;
}

// One row for each variable the program was started with.
TableResult readEnvironment(const ProcessHandle& process)
{
    const ReadResult text = readFile(process.dir(), "environ", kLargeFileLimit);
    if (!text)
        return failed(text.error());
    TextTable table{{"Name", "Value"}, {}, false};
    std::string_view rest(*text);
    while (!rest.empty()) {
        const std::string_view item = rest.substr(0, rest.find('\0'));
        rest.remove_prefix(std::min(rest.size(), item.size() + 1));
        const std::size_t equals = item.find('=');
        if (equals == std::string_view::npos)
            continue;
        if (table.rows.size() == kMaxListRows) {
            table.cut = true;
            break;
        }
        table.rows.push_back({cleanText(item.substr(0, equals), 256), cleanText(item.substr(equals + 1), kMaxTextLength)});
    }
    std::ranges::sort(table.rows);
    return table;
}

// The kernel's names of the limits, and ours.
struct LimitName {
    std::string_view kernel, name;
};
constexpr std::array kLimitNames{
    LimitName{"Max cpu time", "Processor time"},          LimitName{"Max file size", "Size of a file it writes"},
    LimitName{"Max data size", "Own data in memory"},     LimitName{"Max stack size", "Stack of a thread"},
    LimitName{"Max core file size", "Size of a crash report"}, LimitName{"Max resident set", "Memory in RAM"},
    LimitName{"Max processes", "Processes of its user"},  LimitName{"Max open files", "Open files"},
    LimitName{"Max locked memory", "Memory that may not move to swap"}, LimitName{"Max address space", "Address space"},
    LimitName{"Max file locks", "File locks"},            LimitName{"Max pending signals", "Signals waiting"},
    LimitName{"Max msgqueue size", "Message queues"},     LimitName{"Max nice priority", "Best priority it may ask for"},
    LimitName{"Max realtime priority", "Real-time priority"}, LimitName{"Max realtime timeout", "Real-time without a pause"},
};

// "8388608" and "bytes" become "8 MiB"; everything else keeps its number.
std::string limitText(const std::string& value, std::string_view unit)
{
    constexpr std::uint64_t kKibi = 1024;
    if (value == "unlimited")
        return "No limit";
    if (unit == "us")
        return value + " µs";
    if (unit != "bytes")
        return unit == "seconds" ? value + " s" : value;
    std::uint64_t amount = parseNumber<std::uint64_t>(value).value_or(0);
    std::size_t size = 0;
    constexpr std::array<std::string_view, 4> kSizes{" B", " KiB", " MiB", " GiB"};
    for (; size + 1 < kSizes.size() && amount >= kKibi && amount % kKibi == 0; ++size)
        amount /= kKibi;
    return amount == 0 ? value + " B" : std::to_string(amount) + std::string(kSizes[size]);
}

// One row for each limit Linux keeps for the process.
TableResult readLimits(const ProcessHandle& process)
{
    const ReadResult text = readFile(process.dir(), "limits");
    if (!text)
        return failed(text.error());
    TextTable table{{"Limit", "Now", "Can be raised to"}, {}, false};
    std::string_view rest(*text);
    const std::string_view heading = nextLine(rest);
    // Names contain blanks, so the columns are found by the position of their headings.
    const std::size_t soft = heading.find("Soft Limit"), hard = heading.find("Hard Limit"), units = heading.find("Units");
    if (soft == std::string_view::npos || hard == std::string_view::npos || units == std::string_view::npos || soft > hard || hard > units)
        return std::unexpected(ProcessError::Failed);
    while (!rest.empty()) {
        const std::string_view line = nextLine(rest);
        const auto part = [&](std::size_t from, std::size_t to) {
            return from < line.size() ? cleanText(trim(line.substr(from, to - from)), 64) : std::string();
        };
        const std::string name = part(0, soft), unit = part(units, line.size());
        const auto known = std::ranges::find(kLimitNames, std::string_view(name), &LimitName::kernel);
        table.rows.push_back({known == kLimitNames.end() ? name : std::string(known->name), limitText(part(soft, hard), unit), limitText(part(hard, units), unit)});
    }
    return table;
}

}  // namespace

std::optional<ProcessList> processListFromName(std::string_view name) noexcept
{
    const auto found = std::ranges::find(kListNames, name);
    if (found == kListNames.end())
        return std::nullopt;
    return static_cast<ProcessList>(found - kListNames.begin());
}

std::string socketAddress(std::string_view hex)
{
    constexpr std::size_t kIpv4Digits = 8, kIpv6Digits = 32, kWordDigits = 8;
    const std::size_t colon = hex.find(':');
    const std::string_view address = hex.substr(0, colon);
    const auto port = colon == std::string_view::npos ? std::nullopt : parseNumber<std::uint16_t>(hex.substr(colon + 1), 16);
    if (!port || (address.size() != kIpv4Digits && address.size() != kIpv6Digits))
        return "?";
    // Each group of 8 digits is a 32-bit number in this computer's byte order.
    std::array<std::uint32_t, 4> words{};
    for (std::size_t i = 0; i < address.size() / kWordDigits; ++i) {
        const auto word = parseNumber<std::uint32_t>(address.substr(i * kWordDigits, kWordDigits), 16);
        if (!word)
            return "?";
        words[i] = *word;
    }
    std::array<char, INET6_ADDRSTRLEN> text{};
    const bool v6 = address.size() == kIpv6Digits;
    if (::inet_ntop(v6 ? AF_INET6 : AF_INET, words.data(), text.data(), text.size()) == nullptr)
        return "?";
    const std::string host = v6 ? "[" + std::string(text.data()) + "]" : std::string(text.data());
    return host + ":" + (*port == 0 ? "*" : std::to_string(*port));
}

std::expected<TextTable, ProcessError> readProcessList(const ProcessHandle& process, ProcessList list)
{
    switch (list) {
    case ProcessList::Threads: return readThreads(process);
    case ProcessList::Files: return readFiles(process);
    case ProcessList::Connections: return readConnections(process);
    case ProcessList::Environment: return readEnvironment(process);
    case ProcessList::Limits: return readLimits(process);
    }
    return std::unexpected(ProcessError::InvalidArgument);
}

std::string openedText(std::string_view target)
{
    struct Kind {
        std::string_view prefix, end, name;
    };
    constexpr std::array kKinds{Kind{kSocketPrefix, "]", "Socket "}, Kind{"pipe:[", "]", "Pipe "}, Kind{"anon_inode:[", "]", "Inside Linux: "},
                                Kind{"anon_inode:", "", "Inside Linux: "}, Kind{"/memfd:", " (deleted)", "Shared memory: "}};
    for (const Kind& kind : kKinds)
        if (target.size() > kind.prefix.size() + kind.end.size() && target.starts_with(kind.prefix) && target.ends_with(kind.end))
            return std::string(kind.name) + cleanText(target.substr(kind.prefix.size(), target.size() - kind.prefix.size() - kind.end.size()), kMaxTextLength);
    return cleanText(target, kMaxTextLength);
}

}  // namespace argussweep
