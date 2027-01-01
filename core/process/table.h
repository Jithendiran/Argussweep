// All processes, read again and again. Keeps the earlier counters to calculate rates.
#pragma once
#include "core/base/rate.h"
#include "core/collector.h"
#include "core/process/handle.h"
#include "core/process/memory_reads.h"
#include "core/process/sockets.h"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace argussweep {

enum ProcessFlag : std::uint32_t {
    kFlagKernelThread = 1U << 0,
    kFlagWaiting = 1U << 1,       // first reading: rates are not known yet
    kFlagIoDenied = 1U << 2,      // Linux does not show drive use of this process without administrator access
    kFlagDevicesDenied = 1U << 3, // the same for the devices it has open, so also for graphics use
    kFlagUsesCamera = 1U << 4,
    kFlagUsesGpu = 1U << 5,
    kFlagUsesNpu = 1U << 6,
    kFlagUsesNetwork = 1U << 7,   // has a socket that can reach other computers
    kFlagMemoryReads = 1U << 8,   // what it fetches from RAM is counted: the entry "memory" of `uses`
    kFlagMemoryReadsDenied = 1U << 9,  // Linux lets only the administrator count this process
};

// What a process does with one particular device. The id is the one the collectors give the device.
struct DeviceUse {
    std::string device;       // "net:NAME", "volume:MAJOR:MINOR", "gpu:cardN", "gpu-memory:cardN" or "memory"
    double first = 0;         // net: download B/s. gpu: usage in %. gpu-memory: reserved bytes. memory: fetched from RAM, B/s.
    double second = 0;        // net: upload B/s. gpu: graphics memory in bytes. gpu-memory: shared bytes.
    std::uint32_t count = 0;  // net: connections. volume: open files.
};

struct ProcessSample {
    ProcessKey key;
    pid_t parent = 0;
    std::uint32_t user = 0;
    std::string name;
    std::string app;  // see app_id.h
    char state = '?';
    std::uint32_t threads = 0;
    std::int32_t nice = 0;
    double cpuPercent = 0;  // 100 = the whole processor
    std::uint64_t memoryBytes = 0;
    double readRate = 0, writeRate = 0;  // bytes per second
    double gpuPercent = 0;
    std::uint32_t flags = 0;
    std::uint64_t swapBytes = 0;
    std::uint64_t readBytes = 0, writtenBytes = 0;  // since the process started
    std::uint64_t gpuMemoryBytes = 0;
    std::uint32_t connections = 0;             // to other computers
    double receiveRate = 0, sendRate = 0;      // bytes per second, TCP only
    std::vector<DeviceUse> uses;               // the same network and graphics figures per device, and open files per volume
};

class ProcessTable {
public:
    ProcessTable(const SystemPaths& paths, unsigned cpuThreads, SocketReader sockets = readSockets);
    // The result is valid until the next call.
    [[nodiscard]] const std::vector<ProcessSample>& scan(double nowSeconds);
    [[nodiscard]] const std::vector<ProcessSample>& last() const noexcept { return samples_; }
    // Whether the next scans count what each process fetches from RAM. Costs a counter for each thread, so only while
    // someone looks at it; false lets all counters go.
    void countMemoryReads(bool wanted);

private:
    struct Engine {
        std::string card;  // the graphics device it is part of, e.g. "card0"
        std::string name;
        std::uint64_t busyNs = 0;
        CounterRate rate;
    };
    struct Socket {
        std::string adapter;
        std::uint64_t generation = 0;  // when it was last seen
        std::uint64_t owner = 0;       // the generation in which a process was found for it: counted once
        CounterRate received, sent;
        double receiveRate = 0, sendRate = 0;
        bool connected = false;
    };
    // Bytes a process moved to or from drives. When a process it started ends, Linux adds that one's whole use to it:
    // those bytes were shown for the ended one already, and are taken out again.
    struct DriveCounter {
        std::uint64_t last = 0;     // as Linux gave it
        std::uint64_t ended = 0;    // of processes that ended since the last scan, still to be taken out
        std::uint64_t removed = 0;  // taken out so far
        CounterRate rate;
        // The speed since the last scan.
        double update(std::uint64_t bytes, double nowSeconds) noexcept;
    };
    struct Tracked {
        std::uint64_t startTicks = 0;
        std::uint64_t generation = 0;
        pid_t parent = 0;
        std::uint32_t user = 0;
        std::uint32_t deviceFlags = 0;
        bool named = false;
        bool deniedIo = false;
        std::string shortName;
        std::string name;
        std::string app;
        CounterRate cpu;
        DriveCounter read, write;
        std::optional<MemoryReads> memory;
        CounterRate memoryRate;
        bool memoryDenied = false, memoryAsked = false;
        std::uint64_t swapBytes = 0;
        std::vector<std::uint64_t> sockets;
        std::vector<std::pair<int, std::string>> graphicsFiles;  // open files of the graphics driver and their device
        std::vector<DeviceUse> volumes;                          // open files per volume
        std::vector<Engine> engines;
    };

    // Adds one process to the list. A process that ends meanwhile is left out.
    void readOne(int proc, const char* pidText, pid_t pid, double nowSeconds);
    // Finds the processes that ended since the last scan, and tells those that started them what Linux adds to their figures.
    void settleEnded(const std::vector<pid_t>& running);
    // How fast the process fetches data from RAM; starts to count it first.
    void readMemoryReads(const std::string& folder, Tracked& process, ProcessSample& sample, double nowSeconds);
    // Reads the counters of all connections and works out their speeds.
    void refreshSockets(double nowSeconds);
    // Adds the connections of a process to its sample, each connection to one process only.
    void addTraffic(const Tracked& process, ProcessSample& sample);
    // Reads what rarely changes: name, user and app.
    void refreshIdentity(int proc, const std::string& folder, Tracked& process);
    // Looks through the open files of a process for devices, volumes and connections. Costly, so not done every time.
    void refreshDevices(int proc, const std::string& folder, Tracked& process);
    // The graphics card a device node belongs to ("renderD128" is "card0").
    [[nodiscard]] const std::string& cardOf(const std::string& node);
    // What the process read from and wrote to drives, and how fast.
    void readIo(int proc, const std::string& folder, Tracked& process, ProcessSample& sample, double nowSeconds);
    // How much the process keeps the graphics processor busy, and the graphics memory it holds.
    void readGraphics(int proc, const std::string& folder, Tracked& process, ProcessSample& sample, double nowSeconds);

    std::string proc_, sys_;
    std::unordered_map<std::string, std::string> cards_;  // "renderD128" -> "card0"
    unsigned cpuThreads_;
    double ticksPerSecond_;
    std::uint64_t pageBytes_;
    std::uint64_t generation_ = 0;
    std::unordered_map<pid_t, Tracked> tracked_;
    SocketReader readSockets_;
    std::unordered_map<std::uint64_t, Socket> sockets_;
    double lastScan_ = 0;
    bool newSockets_ = false;  // opened since the last scan: their owners have to be looked up
    std::optional<MemoryEvents> memoryEvents_;  // nothing while nobody looks, or for a processor that is not known
    bool countsMemory_ = false;
    std::size_t memoryFiles_ = 0, memoryRoom_ = 0;  // open now, and how many may be
    std::vector<ProcessSample> samples_;
    std::string text_;    // reused read buffer
    std::string folder_;  // reused path buffer
};

}  // namespace argussweep
