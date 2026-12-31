#include "core/collectors/privileged.h"

#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/collectors/common.h"

#include <algorithm>
#include <array>
#include <optional>

namespace argussweep {
namespace {

// What the kernel's most common record names stand for. Longer names first where one is the start of another.
std::string_view cacheMeaning(std::string_view name)
{
    struct Meaning {
        std::string_view start, text;
    };
    constexpr std::array kMeanings{
        Meaning{"dentry", "Names of files and folders"},
        Meaning{"ext4_inode_cache", "Files on ext4 drives"},
        Meaning{"xfs_inode", "Files on XFS drives"},
        Meaning{"btrfs_inode", "Files on Btrfs drives"},
        Meaning{"ovl_inode", "Files in overlays"},
        Meaning{"fat_inode_cache", "Files on FAT drives"},
        Meaning{"shmem_inode_cache", "Files on RAM drives"},
        Meaning{"proc_inode_cache", "Entries of /proc"},
        Meaning{"kernfs_node_cache", "Entries of /sys"},
        Meaning{"sock_inode_cache", "Network and local connections"},
        Meaning{"inode_cache", "Other files"},
        Meaning{"buffer_head", "Drive blocks in the file cache"},
        Meaning{"radix_tree_node", "Index of the file cache"},
        Meaning{"maple_node", "Index of programs' memory"},
        Meaning{"vm_area_struct", "Memory areas of programs"},
        Meaning{"anon_vma", "Memory shared after a program copies itself"},
        Meaning{"task_struct", "Processes and threads"},
        Meaning{"filp", "Open files"},
        Meaning{"skbuff", "Network packets"},
        Meaning{"amdgpu", "Graphics driver"},
        Meaning{"kmalloc", "Small pieces for drivers and other parts"},
    };
    for (const Meaning& meaning : kMeanings)
        if (name.starts_with(meaning.start))
            return meaning.text;
    return {};
}

}  // namespace

std::vector<Device> largestKernelCaches(std::string_view slabinfo, double pageBytes)
{
    constexpr std::size_t kMostCaches = 12;
    struct Cache {
        std::string_view name;
        double bytes, count;
    };
    std::vector<Cache> caches;
    // name active count size per-slab pages-per-slab : tunables 0 0 0 : slabdata active slabs shared
    while (!slabinfo.empty()) {
        std::string_view line = nextLine(slabinfo);
        const std::size_t data = line.find(": slabdata ");
        if (line.starts_with('#') || data == std::string_view::npos)
            continue;
        std::string_view slabs = line.substr(data + 2);
        const auto number = [](std::string_view& from, int skip) {
            for (; skip > 0; --skip)
                (void)nextWord(from);
            return parseNumber<std::uint64_t>(nextWord(from));
        };
        const std::string_view name = nextWord(line);
        const auto count = number(line, 1), pages = number(line, 2), used = number(slabs, 2);
        if (count && pages && used)
            caches.push_back({name, static_cast<double>(*used) * static_cast<double>(*pages) * pageBytes, static_cast<double>(*count)});
    }
    const auto end = caches.begin() + static_cast<std::ptrdiff_t>(std::min(caches.size(), kMostCaches));
    std::ranges::partial_sort(caches, end, std::greater{}, &Cache::bytes);
    std::vector<Device> out;
    for (auto cache = caches.begin(); cache != end; ++cache) {
        const std::string name = cleanText(cache->name, 64);
        const std::string_view meaning = cacheMeaning(cache->name);
        out.push_back({"kernel-cache:" + name, "kernel-cache", "kernel", meaning.empty() ? name : std::string(meaning) + " (" + name + ")",
                       {Reading::number(MetricId::KernelCacheSize, cache->bytes), Reading::number(MetricId::KernelCacheCount, cache->count)}});
    }
    return out;
}

std::vector<Device> PrivilegedHardware::read(double nowSeconds)
{
    constexpr double kShortestSeconds = 1.0;
    if (lastTime_ && nowSeconds - *lastTime_ < kShortestSeconds)
        return last_;
    std::vector<Device> out;
    const std::string base = sys_ + "/class/powercap/";
    for (const std::string& zone : listFolder(base)) {
        // Whole packages only; their parts ("core") are already included.
        const std::string name = readLine(base + zone + "/name");
        if (!name.starts_with("package-"))
            continue;
        const auto energy = readUnsigned(base + zone + "/energy_uj");
        const auto rate = energy ? energy_[zone].update(*energy, nowSeconds) : std::nullopt;
        const auto watts = rate ? std::optional(*rate * kMicro) : std::nullopt;
        out.push_back({"cpu-power:" + name, "cpu-power", "cpu", "Processor " + name.substr(8),
                       {Reading::maybe(MetricId::CpuPower, watts, energy ? Status::Waiting : Status::Unsupported)}});
    }
    lastTime_ = nowSeconds;
    last_ = out;
    return out;
}

}  // namespace argussweep
