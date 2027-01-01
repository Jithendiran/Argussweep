#include "core/process/table.h"

#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/process/app_id.h"

#include <algorithm>
#include <array>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#include <unordered_set>

namespace argussweep {
namespace {

constexpr std::string_view kGraphicsDevice = "/dev/dri/", kCameraDevice = "/dev/video", kNpuDevice = "/dev/accel/";
constexpr std::string_view kEnginePrefix = "drm-engine-", kCapacityPrefix = "drm-engine-capacity-";
constexpr std::string_view kMemoryPrefix = "drm-resident-", kOlderMemoryPrefix = "drm-memory-", kSocketPrefix = "socket:[";
constexpr double kNanosecondsPerSecond = 1e9;
constexpr std::size_t kCutNameLength = 15, kMaxNameLength = 128;
constexpr std::size_t kOtherFiles = 128;  // kept free for everything but the counters of memory
constexpr int kStrictestForHelper = 2;  // of /proc/sys/kernel/perf_event_paranoid
constexpr int kMostParents = 64;  // processes that name each other as parent must not go round for ever
constexpr int kNameEntries = 3;  // of the command line: the program, perhaps an option, and a script

// "12 KiB", "2 MiB" or "4096", as the graphics drivers write sizes.
std::uint64_t parseGraphicsSize(std::string_view text)
{
    const std::uint64_t number = parseNumber<std::uint64_t>(nextWord(text)).value_or(0);
    const std::string_view unit = nextWord(text);
    return number * (unit == "KiB" ? kKiB : unit == "MiB" ? kKiB * kKiB : 1);
}

// Counts an open file for the volume it is on. Only asks what Linux already knows: a slow or broken network drive is
// never contacted.
void countFile(int folder, const char* name, std::vector<DeviceUse>& volumes)
{
    struct statx file {};
    if (::statx(folder, name, AT_STATX_DONT_SYNC | AT_NO_AUTOMOUNT, 0, &file) != 0 || file.stx_dev_major == 0)
        return;  // closed meanwhile, or not on a drive (memory, pipes, /proc)
    const std::string device = "volume:" + std::to_string(file.stx_dev_major) + ":" + std::to_string(file.stx_dev_minor);
    auto found = std::ranges::find(volumes, device, &DeviceUse::device);
    if (found == volumes.end())
        found = volumes.insert(volumes.end(), DeviceUse{.device = device});
    ++found->count;
}

// Graphics memory set aside for graphics: AMD calls it "vram", Intel "local" and "stolen". All else is ordinary RAM.
bool isReservedMemory(std::string_view region)
{
    return region.starts_with("vram") || region.starts_with("local") || region.starts_with("stolen");
}

// The entry of a device in the list of a process; added when it is new.
DeviceUse& useOf(std::vector<DeviceUse>& uses, const std::string& device)
{
    const auto found = std::ranges::find(uses, device, &DeviceUse::device);
    return found != uses.end() ? *found : uses.emplace_back(DeviceUse{.device = device});
}

// Linux cuts names off at 15 characters; the command line often has the full one: as the program, or for a script behind
// the program that runs it ("python3 /usr/bin/long-script-name").
std::string fullName(std::string_view shortName, std::string_view commandLine)
{
    for (int entry = 0; entry < kNameEntries && !commandLine.empty(); ++entry) {
        std::string_view program = commandLine.substr(0, commandLine.find('\0'));
        commandLine.remove_prefix(std::min(commandLine.size(), program.size() + 1));
        // Some programs (Chrome) put their arguments into the first entry: they begin at the first " -".
        program = program.substr(0, program.find(" -"));
        const std::string_view file = program.substr(program.rfind('/') + 1);
        if (file.size() > shortName.size() && file.starts_with(shortName))
            return cleanText(file, kMaxNameLength);
        if (shortName.size() < kCutNameLength)
            break;  // it was not cut off: a longer name further on is something else
    }
    return cleanText(shortName, kMaxNameLength);
}

}  // namespace

ProcessTable::ProcessTable(const SystemPaths& paths, unsigned cpuThreads, SocketReader sockets)
    : proc_(paths.proc), sys_(paths.sys), cpuThreads_(std::max(1U, cpuThreads)), ticksPerSecond_(static_cast<double>(::sysconf(_SC_CLK_TCK))),
      pageBytes_(static_cast<std::uint64_t>(::sysconf(_SC_PAGESIZE))), readSockets_(std::move(sockets))
{
}

const std::vector<ProcessSample>& ProcessTable::scan(double nowSeconds)
{
    samples_.clear();
    ++generation_;
    const UniqueFd proc(::open(proc_.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (!proc)
        return samples_;
    refreshSockets(nowSeconds);
    std::vector<pid_t> running;
    (void)forEachEntry(proc.get(), ".", [&](const char* name) {
        if (const auto pid = parseNumber<pid_t>(name))
            running.push_back(*pid);
        return running.size() < kMaxProcesses;
    });
    settleEnded(running);
    memoryFiles_ = 0;
    for (const auto& [pid, process] : tracked_)
        memoryFiles_ += process.memory ? process.memory->files() : 0;
    for (const pid_t pid : running)
        readOne(proc.get(), std::to_string(pid).c_str(), pid, nowSeconds);
    std::erase_if(tracked_, [this](const auto& item) { return item.second.generation != generation_; });
    return samples_;
}

void ProcessTable::countMemoryReads(bool wanted)
{
    if (wanted == countsMemory_)
        return;
    countsMemory_ = wanted;
    memoryEvents_.reset();
    if (wanted) {
        const ReadResult text = readFile(proc_ + "/cpuinfo", kLargeFileLimit);
        // Debian and Ubuntu set this so high that not even the helper may count: then nobody's figure is known, and
        // "needs administrator" would promise something that unlocking cannot give.
        const auto strictness = readUnsigned(proc_ + "/sys/kernel/perf_event_paranoid");
        if (text && strictness.value_or(0) <= kStrictestForHelper)
            memoryEvents_ = memoryEvents(*text);
        const std::size_t files = memoryEvents_ ? allowManyFiles() : 0;
        memoryRoom_ = files > kOtherFiles ? files - kOtherFiles : 0;
        return;
    }
    for (auto& [pid, process] : tracked_) {
        process.memory.reset();
        process.memoryRate.reset();
        process.memoryDenied = process.memoryAsked = false;
    }
}

double ProcessTable::DriveCounter::update(std::uint64_t bytes, double nowSeconds) noexcept
{
    const std::uint64_t known = std::min(ended, bytes > last ? bytes - last : 0);
    removed += known;
    ended = 0;
    last = bytes;
    return rate.update(bytes - removed, nowSeconds).value_or(0);
}

void ProcessTable::settleEnded(const std::vector<pid_t>& running)
{
    const std::unordered_set<pid_t> alive(running.begin(), running.end());
    for (const auto& [pid, process] : tracked_) {
        if (alive.contains(pid) || (process.read.last == 0 && process.write.last == 0))
            continue;
        // When the one that started it ended as well, the next one above got the bytes of both.
        auto above = tracked_.find(process.parent);
        for (int steps = 0; steps < kMostParents && above != tracked_.end() && !alive.contains(above->first); ++steps)
            above = tracked_.find(above->second.parent);
        if (above == tracked_.end() || !alive.contains(above->first))
            continue;
        above->second.read.ended += process.read.last;
        above->second.write.ended += process.write.last;
    }
}

void ProcessTable::readMemoryReads(const std::string& folder, Tracked& process, ProcessSample& sample, double nowSeconds)
{
    if (!memoryEvents_)
        return;
    if (!process.memoryAsked) {
        process.memoryAsked = true;
        auto reads = MemoryReads::open(proc_ + "/" + folder + "task", *memoryEvents_, memoryRoom_ > memoryFiles_ ? memoryRoom_ - memoryFiles_ : 0);
        if (reads) {
            memoryFiles_ += reads->files();
            process.memory = std::move(*reads);
        } else {
            process.memoryDenied = reads.error() == CountError::Denied;
        }
    }
    if (process.memoryDenied)
        sample.flags |= kFlagMemoryReadsDenied;
    if (!process.memory)
        return;
    if (const auto rate = process.memoryRate.update(process.memory->bytes(), nowSeconds)) {
        sample.flags |= kFlagMemoryReads;
        useOf(sample.uses, "memory").first = *rate;
    }
}

void ProcessTable::refreshSockets(double nowSeconds)
{
    newSockets_ = false;
    for (const SocketSample& sample : readSockets_()) {
        const auto [place, isNew] = sockets_.try_emplace(sample.id);
        Socket& socket = place->second;
        newSockets_ |= isNew;
        if (isNew && generation_ > 1) {
            // Opened since the last scan, so its counters started at zero then.
            (void)socket.received.update(0, lastScan_);
            (void)socket.sent.update(0, lastScan_);
        }
        socket.generation = generation_;
        socket.connected = sample.connected;
        socket.adapter = sample.adapter;
        socket.receiveRate = socket.received.update(sample.received, nowSeconds).value_or(0);
        socket.sendRate = socket.sent.update(sample.sent, nowSeconds).value_or(0);
    }
    std::erase_if(sockets_, [this](const auto& item) { return item.second.generation != generation_; });
    lastScan_ = nowSeconds;
}

void ProcessTable::addTraffic(const Tracked& process, ProcessSample& sample)
{
    for (const std::uint64_t id : process.sockets) {
        const auto found = sockets_.find(id);
        if (found == sockets_.end() || found->second.owner == generation_)
            continue;  // closed, or shared with a process that was already counted
        Socket& socket = found->second;
        socket.owner = generation_;
        sample.flags |= kFlagUsesNetwork;
        sample.connections += socket.connected ? 1 : 0;
        sample.receiveRate += socket.receiveRate;
        sample.sendRate += socket.sendRate;
        if (socket.adapter.empty())
            continue;
        DeviceUse& use = useOf(sample.uses, "net:" + socket.adapter);
        use.first += socket.receiveRate;
        use.second += socket.sendRate;
        use.count += socket.connected ? 1 : 0;
    }
}

void ProcessTable::readOne(int proc, const char* pidText, pid_t pid, double nowSeconds)
{
    folder_.assign(pidText).append("/");
    const std::size_t base = folder_.size();
    folder_ += "stat";
    const int error = readInto(proc, folder_.c_str(), text_);
    folder_.resize(base);
    if (error != 0)
        return;  // it ended between listing and reading
    const auto stat = parseProcessStat(text_);
    if (!stat)
        return;

    Tracked& process = tracked_[pid];
    if (process.startTicks != stat->startTicks) {
        process = {};  // a new process, or a new owner of the number
        process.startTicks = stat->startTicks;
    }
    process.generation = generation_;
    process.parent = stat->parent;

    ProcessSample sample;
    sample.key = {pid, stat->startTicks};
    sample.parent = stat->parent;
    sample.state = stat->state;
    sample.threads = stat->threads;
    sample.nice = stat->nice;
    sample.memoryBytes = stat->residentPages * pageBytes_;
    const bool kernelThread = stat->isKernelThread();
    if (const auto rate = process.cpu.update(stat->cpuTicks, nowSeconds))
        sample.cpuPercent = std::min(kPercent, *rate / ticksPerSecond_ / cpuThreads_ * kPercent);
    else
        sample.flags |= kFlagWaiting;

    // Names, owners and open devices change rarely. Spreading them over the samples keeps every sample equally short.
    const auto turn = [&](unsigned every) { return (generation_ + static_cast<std::uint64_t>(pid)) % every == 0; };
    if (!process.named || process.shortName != stat->name || (!kernelThread && turn(kIdentityRefreshSamples))) {
        process.shortName = stat->name;  // `stat` points into text_, which is read into below: last use of it
        refreshIdentity(proc, folder_, process);
        if (!kernelThread)
            refreshDevices(proc, folder_, process);
    } else if (!kernelThread && (turn(kOpenFilesRefreshSamples) || (newSockets_ && !process.sockets.empty()))) {
        refreshDevices(proc, folder_, process);
    }
    sample.user = process.user;
    sample.name = process.name;
    sample.app = process.app;
    sample.flags |= process.deviceFlags | (kernelThread ? kFlagKernelThread : 0U);
    if (!kernelThread) {
        readIo(proc, folder_, process, sample, nowSeconds);
        readGraphics(proc, folder_, process, sample, nowSeconds);
        addTraffic(process, sample);
        readMemoryReads(folder_, process, sample, nowSeconds);
        sample.swapBytes = process.swapBytes;
        sample.uses.insert(sample.uses.end(), process.volumes.begin(), process.volumes.end());
    }
    samples_.push_back(std::move(sample));
}

void ProcessTable::refreshIdentity(int proc, const std::string& folder, Tracked& process)
{
    process.named = true;
    process.name = cleanText(process.shortName, kMaxNameLength);
    if (readInto(proc, (folder + "status").c_str(), text_) == 0)
        if (const auto users = findField(text_, "Uid")) {
            std::string_view rest(*users);
            (void)nextWord(rest);  // who started it; the second number is whose rights it runs with, as `ps` shows
            process.user = parseNumber<std::uint32_t>(nextWord(rest)).value_or(0);
        }
    if (readInto(proc, (folder + "cmdline").c_str(), text_, kMaxTextLength) == 0 && !text_.empty())
        process.name = fullName(process.shortName, text_);
    if (readInto(proc, (folder + "cgroup").c_str(), text_) == 0)
        process.app = appIdFromCgroup(cgroupPath(text_));
    process.deniedIo = false;  // the owner may have changed: try again
}

void ProcessTable::refreshDevices(int proc, const std::string& folder, Tracked& process)
{
    process.deviceFlags = 0;
    process.graphicsFiles.clear();
    process.sockets.clear();
    process.volumes.clear();
    if (readInto(proc, (folder + "status").c_str(), text_) == 0)
        process.swapBytes = parseBytes(findField(text_, "VmSwap").value_or("")).value_or(0);
    const UniqueFd files(::openat(proc, (folder + "fd").c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (!files) {
        process.deviceFlags = kFlagDevicesDenied;
        return;
    }
    (void)forEachEntry(files.get(), ".", [&](const char* name) {
        std::array<char, 32> target;  // long enough to recognise a device; the rest of the name does not matter
        const ssize_t length = ::readlinkat(files.get(), name, target.data(), target.size());
        const std::string_view link(target.data(), length > 0 ? static_cast<std::size_t>(length) : 0);
        if (link.starts_with(kGraphicsDevice)) {
            process.deviceFlags |= kFlagUsesGpu;
            if (const auto number = parseNumber<int>(name))
                process.graphicsFiles.emplace_back(*number, std::string(link.substr(kGraphicsDevice.size())));
        } else if (link.starts_with(kCameraDevice)) {
            process.deviceFlags |= kFlagUsesCamera;
        } else if (link.starts_with(kNpuDevice)) {
            process.deviceFlags |= kFlagUsesNpu;
        } else if (link.starts_with(kSocketPrefix) && link.ends_with(']')) {
            if (const auto id = parseNumber<std::uint64_t>(link.substr(kSocketPrefix.size(), link.size() - kSocketPrefix.size() - 1)))
                process.sockets.push_back(*id);
        } else if (link.starts_with('/') && !link.starts_with("/dev/")) {
            countFile(files.get(), name, process.volumes);
        }
        return true;
    });
}

const std::string& ProcessTable::cardOf(const std::string& node)
{
    std::string& card = cards_[node];
    if (card.empty()) {
        card = node;
        // A "renderD" node and its "card" node are two doors to the same device.
        for (const std::string& name : listFolder(sys_ + "/class/drm/" + node + "/device/drm"))
            if (name.starts_with("card"))
                card = name;
    }
    return card;
}

void ProcessTable::readIo(int proc, const std::string& folder, Tracked& process, ProcessSample& sample, double nowSeconds)
{
    if (!process.deniedIo) {
        const int error = readInto(proc, (folder + "io").c_str(), text_);
        if (error == 0) {
            const auto counter = [&](std::string_view key) {
                const auto field = findField(text_, key);
                return field ? parseNumber<std::uint64_t>(*field).value_or(0) : 0;
            };
            sample.readBytes = counter("read_bytes");
            sample.writtenBytes = counter("write_bytes");
            sample.readRate = process.read.update(sample.readBytes, nowSeconds);
            sample.writeRate = process.write.update(sample.writtenBytes, nowSeconds);
            return;
        }
        process.deniedIo = true;
    }
    sample.flags |= kFlagIoDenied;
}

void ProcessTable::readGraphics(int proc, const std::string& folder, Tracked& process, ProcessSample& sample, double nowSeconds)
{
    if (process.graphicsFiles.empty())
        return;
    for (Engine& engine : process.engines)
        engine.busyNs = 0;
    std::vector<std::string> clients;  // one client can be open under several numbers: count it once
    std::vector<DeviceUse> cards;
    for (const auto& [file, node] : process.graphicsFiles) {
        if (readInto(proc, (folder + "fdinfo/" + std::to_string(file)).c_str(), text_) != 0)
            continue;
        const auto client = findField(text_, "drm-client-id");
        if (!client)
            continue;
        const std::string& card = cardOf(node);
        const std::string key = card + "/" + std::string(*client);  // the numbers are per device
        if (std::ranges::contains(clients, key))
            continue;
        clients.push_back(key);
        (void)useOf(cards, "gpu:" + card);  // listed also when the driver says nothing about memory
        // Newer drivers write both names for the same memory.
        const std::string_view memory = text_.contains(kMemoryPrefix) ? kMemoryPrefix : kOlderMemoryPrefix;
        std::string_view rest(text_);
        while (!rest.empty()) {
            std::string_view line = nextLine(rest);
            if (line.starts_with(memory)) {
                // "drm-resident-vram: 12 KiB": the word behind the last dash names the part of the memory.
                const std::size_t end = std::min(line.size(), line.find(':'));
                const std::string_view region = line.substr(memory.size(), end - memory.size());
                line.remove_prefix(std::min(line.size(), end + 1));
                const std::uint64_t bytes = parseGraphicsSize(line);
                sample.gpuMemoryBytes += bytes;
                useOf(cards, "gpu:" + card).second += static_cast<double>(bytes);
                DeviceUse& parts = useOf(cards, "gpu-memory:" + card);  // taken anew: adding one can move the others
                (isReservedMemory(region) ? parts.first : parts.second) += static_cast<double>(bytes);
                continue;
            }
            if (!line.starts_with(kEnginePrefix) || line.starts_with(kCapacityPrefix))
                continue;
            line.remove_prefix(kEnginePrefix.size());
            const std::size_t colon = line.find(':');
            if (colon == std::string_view::npos)
                continue;
            const std::string_view name = line.substr(0, colon);
            line.remove_prefix(colon + 1);
            const std::uint64_t busy = parseNumber<std::uint64_t>(nextWord(line)).value_or(0);
            auto engine = std::ranges::find_if(process.engines, [&](const Engine& e) { return e.name == name && e.card == card; });
            if (engine == process.engines.end())
                engine = process.engines.insert(process.engines.end(), Engine{card, std::string(name), 0, {}});
            engine->busyNs += busy;
        }
    }
    // Parts of the graphics processor work side by side, so the busiest part is the usage, not the sum.
    for (Engine& engine : process.engines)
        if (const auto rate = engine.rate.update(engine.busyNs, nowSeconds)) {
            const double percent = std::min(kPercent, *rate / kNanosecondsPerSecond * kPercent);
            sample.gpuPercent = std::max(sample.gpuPercent, percent);
            DeviceUse& use = useOf(cards, "gpu:" + engine.card);
            use.first = std::max(use.first, percent);
        }
    sample.uses.insert(sample.uses.end(), cards.begin(), cards.end());
}

}  // namespace argussweep
