#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/base/rate.h"
#include "core/collectors/collectors.h"
#include "core/collectors/common.h"
#include "core/collectors/link.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <map>
#include <set>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysmacros.h>

namespace argussweep {
namespace {

// Columns of /sys/block/*/stat that are used.
constexpr std::size_t kReadSectors = 2, kWrittenSectors = 6, kBusyMilliseconds = 9, kStatColumns = 11;

struct Mount {
    std::string number;  // "259:2": what files on it say they are on
    std::string drive;   // the number of the partition. Another one for file systems with several parts (btrfs)
    std::string folder;
    std::string format;
    std::string source;  // "/dev/nvme0n1p2"
};

struct DiskRates {
    CounterRate read, write, busy;
};

class StorageCollector final : public Collector {
public:
    explicit StorageCollector(const SystemPaths& paths) : proc_(paths.proc), sys_(paths.sys), udev_(paths.udev) {}
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Storage; }

    [[nodiscard]] std::vector<Device> collect(double nowSeconds) override
    {
        std::vector<Device> out;
        const std::vector<Mount> mounts = readMounts();
        std::set<std::string> seen;
        for (const std::string& disk : listFolder(sys_ + "/block")) {
            const auto sectors = readUnsigned(sys_ + "/block/" + disk + "/size");
            // Loop devices and empty card readers are not drives people know.
            if (disk.starts_with("loop") || disk.starts_with("dm-") || sectors.value_or(0) == 0)
                continue;
            seen.insert(disk);
            out.push_back(readDisk(disk, *sectors, nowSeconds));
            appendSensors(disk, out);
            appendVolumes(disk, mounts, out);
        }
        forgetMissing(rates_, seen);
        // The small volumes the computer starts from are the least interesting: after all others.
        std::ranges::stable_partition(out, [](const Device& device) { return device.kind != "volume" || !device.name.starts_with("/boot"); });
        return out;
    }

private:
    [[nodiscard]] Device readDisk(const std::string& disk, std::uint64_t sectors, double nowSeconds);
    void appendVolumes(const std::string& disk, const std::vector<Mount>& mounts, std::vector<Device>& out) const;
    [[nodiscard]] std::vector<Mount> readMounts() const;

    // One line of what udev found out about a drive or partition with this number, such as "ID_FS_LABEL".
    [[nodiscard]] std::string udevField(const std::string& number, std::string_view key) const;
    void appendSensors(const std::string& disk, std::vector<Device>& out) const;

    std::string proc_, sys_, udev_;
    std::map<std::string, DiskRates> rates_;
};

Device StorageCollector::readDisk(const std::string& disk, std::uint64_t sectors, double nowSeconds)
{
    const std::string folder = sys_ + "/block/" + disk;
    const bool ram = disk.starts_with("zram");
    std::string name = cleanText(readLine(folder + "/device/model"), 128);
    if (name.empty())
        name = ram ? "Compressed memory (zram)" : disk;

    std::array<std::uint64_t, kStatColumns> stat{};
    const std::string line = readLine(folder + "/stat");
    std::string_view rest(line);
    bool valid = true;
    for (std::uint64_t& column : stat) {
        const auto number = parseNumber<std::uint64_t>(nextWord(rest));
        valid = valid && number.has_value();
        column = number.value_or(0);
    }
    const Status why = valid ? Status::Waiting : Status::Failed;
    std::optional<double> read, write, busy;
    if (valid) {
        DiskRates& rates = rates_[disk];
        read = rates.read.update(stat[kReadSectors] * kSectorBytes, nowSeconds);
        write = rates.write.update(stat[kWrittenSectors] * kSectorBytes, nowSeconds);
        busy = rates.busy.update(stat[kBusyMilliseconds], nowSeconds);  // busy ms per second
        if (busy)
            busy = std::min(kPercent, *busy * kMilli * kPercent);
    }
    const auto total = [&](std::size_t column) {
        return valid ? std::optional(stat[column] * kSectorBytes) : std::nullopt;
    };
    const bool rotates = readUnsigned(folder + "/queue/rotational").value_or(0) == 1;
    const bool removable = readUnsigned(folder + "/removable").value_or(0) == 1;
    // A USB drive is known by the way to it in sysfs.
    std::error_code error;
    const std::string way = std::filesystem::canonical(folder + "/device", error).string();
    const char* type = ram ? "ram" : way.contains("/usb") || removable ? "usbdrive" : disk.starts_with("nvme") ? "nvme" : rotates ? "harddisk" : "ssd";
    const char* const bus = way.contains("/usb") ? "USB" : disk.starts_with("nvme") ? "NVMe" : way.contains("/ata") ? "SATA" : nullptr;
    const std::string maker = cleanText(readLine(folder + "/device/vendor"), 64);
    const std::string number = readLine(folder + "/dev");
    Device drive{"disk:" + disk, "disk", "", std::move(name),
            {
                Reading::maybe(MetricId::DiskReadRate, read, why),
                Reading::maybe(MetricId::DiskWriteRate, write, why),
                Reading::maybe(MetricId::DiskBusy, busy, why),
                Reading::maybe(MetricId::DiskReadTotal, total(kReadSectors), Status::Failed),
                Reading::maybe(MetricId::DiskWriteTotal, total(kWrittenSectors), Status::Failed),
                Reading::number(MetricId::DiskSize, static_cast<double>(sectors) * static_cast<double>(kSectorBytes)),
                Reading::maybe(MetricId::DiskLogicalBlock, readUnsigned(folder + "/queue/logical_block_size")),
                Reading::maybe(MetricId::DiskPhysicalBlock, readUnsigned(folder + "/queue/physical_block_size")),
                Reading::text(MetricId::DiskKind, ram ? "Memory" : rotates ? "Hard disk" : "SSD"),
                Reading::maybe(MetricId::DiskTemperature, hwmonTemperature(sys_, folder + "/device")),
                Reading::text(MetricId::DiskRemovable, removable ? "Yes" : "No"),
                Reading::text(MetricId::DeviceType, type),
                Reading::maybeText(MetricId::DiskBus, bus == nullptr ? "" : bus),
                Reading::text(MetricId::DiskNode, "/dev/" + disk),
                Reading::maybeText(MetricId::DiskPartitionTable, udevField(number, "ID_PART_TABLE_TYPE")),
                // SATA drives all say "ATA" and NVMe drives give a number: neither is the name of a company.
                Reading::maybeText(MetricId::DiskMaker, maker == "ATA" || maker.starts_with("0x") ? "" : maker),
                Reading::maybeText(MetricId::DiskModel, cleanText(readLine(folder + "/device/model"), 128)),
                Reading::maybeText(MetricId::DiskFirmware, cleanText(readLine(folder + "/device/firmware_rev"), 64)),
            }};
    if (!ram)
        appendLinks(drive.readings, driveLinks(sys_, folder));
    return drive;
}

std::string StorageCollector::udevField(const std::string& number, std::string_view key) const
{
    const ReadResult text = readFile(udev_ + "/b" + number);
    std::string_view rest = text ? std::string_view(*text) : std::string_view();
    while (!rest.empty()) {
        std::string_view line = nextLine(rest);
        if (!line.starts_with("E:"))
            continue;
        line.remove_prefix(2);
        if (line.starts_with(key) && line.substr(key.size()).starts_with('='))
            return cleanText(line.substr(key.size() + 1), 128);
    }
    return {};
}

// Drives with several temperatures: the first one is that of the drive, the others are listed as parts of it.
void StorageCollector::appendSensors(const std::string& disk, std::vector<Device>& out) const
{
    const std::string folder = hwmonFolder(sys_, sys_ + "/block/" + disk + "/device");
    if (folder.empty())
        return;
    constexpr unsigned kLastSensor = 9;  // NVMe has one for the drive and up to eight more
    for (unsigned i = 2; i <= kLastSensor; ++i) {
        const std::string stem = "temp" + std::to_string(i);
        const auto celsius = readScaled(folder + "/" + stem + "_input", kMilli);
        if (!celsius)
            continue;
        std::string label = cleanText(readLine(folder + "/" + stem + "_label"), 64);
        out.push_back({"disk-sensor:" + disk + ":" + stem, "disk-sensor", "disk:" + disk, label.empty() ? "Sensor " + std::to_string(i) : std::move(label),
                       {Reading::number(MetricId::SensorTemperature, *celsius)}});
    }
}

std::vector<Mount> StorageCollector::readMounts() const
{
    std::vector<Mount> mounts;
    const ReadResult text = readFile(proc_ + "/self/mountinfo", kLargeFileLimit);
    if (!text)
        return mounts;
    std::string_view rest(*text);
    while (!rest.empty()) {
        // 36 35 98:0 /root /mount/point options [optional ...] - format source options
        std::string_view line = nextLine(rest);
        const std::size_t separator = line.find(" - ");
        if (separator == std::string_view::npos)
            continue;
        std::string_view tail = line.substr(separator + 3);
        (void)nextWord(line);
        (void)nextWord(line);
        const std::string_view number = nextWord(line);
        (void)nextWord(line);
        const std::string_view folder = nextWord(line);
        const std::string_view format = nextWord(tail), source = nextWord(tail);
        // Only volumes on a local drive: asking a network or FUSE folder for its size can hang when the server is gone.
        if (!source.starts_with("/dev/") || format.starts_with("fuse"))
            continue;
        std::string drive(number);
        if (struct stat node {}; number.starts_with("0:") && ::stat(std::string(source).c_str(), &node) == 0)
            drive = std::to_string(major(node.st_rdev)) + ":" + std::to_string(minor(node.st_rdev));
        // The same volume can be mounted in several places; the first one is where it was put.
        if (std::ranges::none_of(mounts, [&](const Mount& mount) { return mount.drive == drive; }))
            mounts.push_back({std::string(number), drive, unescape(folder), std::string(format), std::string(source)});
    }
    return mounts;
}

void StorageCollector::appendVolumes(const std::string& disk, const std::vector<Mount>& mounts, std::vector<Device>& out) const
{
    const std::string folder = sys_ + "/block/" + disk;
    std::vector<std::string> numbers{readLine(folder + "/dev")};
    for (const std::string& part : listFolder(folder))
        if (part.starts_with(disk)) {
            numbers.push_back(readLine(folder + "/" + part + "/dev"));
            // Encrypted and combined volumes (device mapper) sit on top of a partition.
            for (const std::string& holder : listFolder(folder + "/" + part + "/holders"))
                numbers.push_back(readLine(sys_ + "/block/" + holder + "/dev"));
        }
    for (const Mount& mount : mounts) {
        if (!std::ranges::contains(numbers, mount.drive))
            continue;
        struct statvfs space {};
        if (::statvfs(mount.folder.c_str(), &space) != 0)
            continue;
        const double unit = static_cast<double>(space.f_frsize);
        const double used = static_cast<double>(space.f_blocks - std::min(space.f_blocks, space.f_bfree)) * unit;
        const double free = static_cast<double>(space.f_bavail) * unit;
        // Same rule as `df`: space reserved for the administrator is not counted as free.
        const auto usage = percentOf(used, used + free);
        out.push_back({"volume:" + mount.number, "volume", "disk:" + disk, cleanText(mount.folder, 256),
                       {
                           Reading::maybe(MetricId::VolumeUsage, usage),
                           Reading::number(MetricId::VolumeUsed, used),
                           Reading::number(MetricId::VolumeFree, free),
                           Reading::number(MetricId::VolumeTotal, static_cast<double>(space.f_blocks) * unit),
                           Reading::text(MetricId::VolumeFormat, mount.format),
                           Reading::maybeText(MetricId::VolumeLabel, udevField(mount.drive, "ID_FS_LABEL")),
                           Reading::text(MetricId::VolumeDevice, cleanText(mount.source, 128)),
                       }});
    }
}

}  // namespace

std::unique_ptr<Collector> makeStorageCollector(const SystemPaths& paths) { return std::make_unique<StorageCollector>(paths); }

}  // namespace argussweep
