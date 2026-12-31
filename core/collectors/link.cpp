#include "core/collectors/link.h"

#include "core/base/file.h"
#include "core/base/parse.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>

namespace argussweep {
namespace {

constexpr double kBitsPerByte = 8, kGiga = 1e9, kMega = 1e6;
constexpr unsigned kMostLanes = 32;

// The share of the bits on the wire that carry data: the rest keeps the two ends in step.
constexpr double kEightOfTen = 8.0 / 10.0;          // PCIe 1 and 2, SATA, USB 5 Gbit/s
constexpr double kMostOfPcie3 = 128.0 / 130.0;      // PCIe 3 to 5
constexpr double kMostOfPcie6 = 242.0 / 256.0;      // PCIe 6
constexpr double kMostOfUsb10 = 128.0 / 132.0;      // USB 10 Gbit/s and more

// The place of a folder after all links are followed; empty when it is not there.
std::string wayTo(const std::string& folder)
{
    std::error_code error;
    const std::string way = std::filesystem::canonical(folder, error).string();
    return error ? std::string() : way;
}

// The number at the start of a file such as "16.0 GT/s PCIe" or "6.0 Gbps"; nothing for "Unknown".
std::optional<double> leadingNumber(const std::string& path)
{
    const std::string line = readLine(path);
    std::string_view rest(line);
    const auto number = parseDecimal(nextWord(rest));
    return number && *number > 0 ? number : std::nullopt;
}

// A number without needless digits: "6", "1.5".
std::string plain(double value)
{
    const auto tenths = static_cast<std::uint64_t>(value * 10 + 0.5);
    return std::to_string(tenths / 10) + (tenths % 10 == 0 ? std::string() : "." + std::to_string(tenths % 10));
}

// "current" or "max" speed and width of one PCI Express port.
std::optional<Link> pcieLink(const std::string& folder, const std::string& which)
{
    const auto transfers = leadingNumber(folder + "/" + which + "_link_speed");
    const auto lanes = parseNumber<unsigned>(readLine(folder + "/" + which + "_link_width"));
    if (!transfers || !lanes || *lanes == 0 || *lanes > kMostLanes)
        return std::nullopt;
    struct Generation {
        double transfers;
        int number;
        double share;
    };
    constexpr Generation kGenerations[] = {{2.5, 1, kEightOfTen},  {5, 2, kEightOfTen},    {8, 3, kMostOfPcie3},
                                           {16, 4, kMostOfPcie3}, {32, 5, kMostOfPcie3}, {64, 6, kMostOfPcie6}};
    for (const Generation& generation : kGenerations)
        if (*transfers == generation.transfers)
            return Link{"PCIe " + std::to_string(generation.number) + ".0 ×" + std::to_string(*lanes),
                        *transfers * kGiga * *lanes * generation.share / kBitsPerByte};
    return std::nullopt;
}

// The slower of two connections; a missing one counts as the other.
std::optional<Link> slower(const std::optional<Link>& one, const std::optional<Link>& other)
{
    if (!one || !other)
        return one ? one : other;
    return one->bytesPerSecond <= other->bytesPerSecond ? one : other;
}

// SATA speeds come in three steps, told by their number (1, 2, 3) or as a text.
std::optional<double> sataStep(unsigned step)
{
    constexpr double kGigabits[] = {1.5, 3, 6};
    return step >= 1 && step <= 3 ? std::optional(kGigabits[step - 1]) : std::nullopt;
}

// The SATA connection for a speed in gigabits per second; nothing when it is unknown.
std::optional<Link> sataLink(std::optional<double> gigabits)
{
    if (!gigabits)
        return std::nullopt;
    return Link{"SATA " + plain(*gigabits) + " Gbit/s", *gigabits * kGiga * kEightOfTen / kBitsPerByte};
}

// The number that follows `word` in a path such as ".../ata2/host1/...".
std::optional<unsigned> numberAfter(std::string_view way, std::string_view word)
{
    for (std::size_t at = way.find(word); at != std::string_view::npos; at = way.find(word, at + 1)) {
        const std::size_t start = at + word.size(), end = way.find('/', start);
        if (const auto number = parseNumber<unsigned>(way.substr(start, end - start)))
            return number;
    }
    return std::nullopt;
}

// The fastest step a drive says it has: word 76 of what it tells about itself, which Linux keeps as text.
std::optional<double> driveTop(const std::string& path)
{
    constexpr std::size_t kCapabilities = 76;
    const ReadResult file = readFile(path);
    if (!file)
        return std::nullopt;
    std::string_view rest(*file);
    std::string_view word;
    for (std::size_t i = 0; i <= kCapabilities; ++i) {
        while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\n'))
            rest.remove_prefix(1);
        const std::size_t end = std::min(rest.find_first_of(" \n"), rest.size());
        word = rest.substr(0, end);
        rest.remove_prefix(end);
    }
    const auto bits = parseNumber<unsigned>(word, 16);
    if (!bits || *bits == 0xffff)
        return std::nullopt;
    for (unsigned step = 3; step >= 1; --step)
        if ((*bits >> step) & 1U)
            return sataStep(step);
    return std::nullopt;
}

// The fastest step the controller offers, from its register of abilities (AHCI, "interface speed support").
std::optional<double> controllerTop(const std::string& path)
{
    const auto capabilities = parseNumber<std::uint32_t>(readLine(path), 16);
    return capabilities ? sataStep((*capabilities >> 20) & 0xfU) : std::nullopt;
}

// One byte of a block of data, as a number from 0 to 255.
unsigned byteAt(std::string_view bytes, std::size_t at) { return static_cast<unsigned char>(bytes[at]); }

// `length` bytes from `at`, read little-endian into one number; never reads past the end of `bytes`.
std::uint32_t wordAt(std::string_view bytes, std::size_t at, std::size_t length)
{
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < length; ++i)
        value |= byteAt(bytes, at + i) << (8 * i);
    return value;
}

// Bytes per second that a USB connection of this speed carries.
double usbBytes(double bitsPerSecond)
{
    const double share = bitsPerSecond > 5'000 * kMega ? kMostOfUsb10 : bitsPerSecond == 5'000 * kMega ? kEightOfTen : 1.0;
    return bitsPerSecond * share / kBitsPerByte;
}

}  // namespace

Links pcieLinks(const std::string& folder)
{
    Links links;
    std::error_code error;
    links.present = std::filesystem::exists(folder + "/current_link_speed", error);
    if (!links.present || readLine(folder + "/power/runtime_status") == "suspended")
        return links;
    links.now = pcieLink(folder, "current");
    links.most = pcieLink(folder, "max");
    // The port above may offer less than the part: then that is the most this connection can do.
    if (const std::string way = wayTo(folder); links.most && !way.empty())
        links.most = slower(links.most, pcieLink(std::filesystem::path(way).parent_path().string(), "max"));
    return links;
}

Links sataLinks(const std::string& sys, const std::string& folder)
{
    const std::string way = wayTo(folder);
    const auto port = numberAfter(way, "/ata"), host = numberAfter(way, "/host");
    if (!port)
        return {};
    Links links{true, {}, {}};
    links.now = sataLink(leadingNumber(sys + "/class/ata_link/link" + std::to_string(*port) + "/sata_spd"));
    std::optional<double> top = driveTop(sys + "/class/ata_device/dev" + std::to_string(*port) + ".0/id");
    if (top && host)
        if (const auto offered = controllerTop(sys + "/class/scsi_host/host" + std::to_string(*host) + "/ahci_host_caps"))
            top = std::min(*top, *offered);
    links.most = sataLink(top);
    return links;
}

std::string usbName(double bitsPerSecond)
{
    const double megabits = bitsPerSecond / kMega;
    return megabits <= 12 ? "USB 1.1" : megabits <= 480 ? "USB 2.0" : megabits <= 5'000 ? "USB 3.0" : megabits <= 10'000 ? "USB 3.1"
           : megabits <= 20'000 ? "USB 3.2" : "USB4";
}

std::optional<double> usbAbility(std::string_view bytes, unsigned lanes)
{
    constexpr std::size_t kHeader = 5, kCapabilityHeader = 3, kSuperSpeedLength = 10, kPlusHeader = 12;
    constexpr unsigned kList = 0x0f, kCapability = 0x10, kSuperSpeed = 0x03, kSuperSpeedPlus = 0x0a, kFiveGigabit = 0x08;
    if (bytes.size() < kHeader || byteAt(bytes, 1) != kList)
        return std::nullopt;
    std::optional<double> top;
    const auto better = [&](double speed) { top = std::max(top.value_or(0), speed); };
    for (std::size_t at = byteAt(bytes, 0); at >= kHeader && at + kCapabilityHeader <= bytes.size();) {
        const std::size_t length = byteAt(bytes, at);
        if (length < kCapabilityHeader || at + length > bytes.size() || byteAt(bytes, at + 1) != kCapability)
            break;
        const unsigned kind = byteAt(bytes, at + 2);
        if (kind == kSuperSpeed && length >= kSuperSpeedLength && (wordAt(bytes, at + 4, 2) & kFiveGigabit))
            better(5'000 * kMega);
        if (kind == kSuperSpeedPlus && length >= kPlusHeader) {
            // A list of speeds of one lane: a unit (bit, thousand, million or thousand million a second) and a number.
            for (std::size_t item = at + kPlusHeader; item + 4 <= at + length; item += 4) {
                const std::uint32_t speed = wordAt(bytes, item, 4);
                double unit = 1;
                for (std::uint32_t step = (speed >> 4) & 3U; step > 0; --step)
                    unit *= 1'000;
                better((speed >> 16) * unit * std::max(lanes, 1U));
            }
        }
        at += length;
    }
    return top;
}

UsbSpeeds usbSpeeds(const std::string& folder)
{
    UsbSpeeds speeds;
    if (const auto megabits = parseDecimal(readLine(folder + "/speed")); megabits && *megabits > 0)
        speeds.now = *megabits * kMega;
    const ReadResult abilities = readFile(folder + "/bos_descriptors");
    if (abilities)
        speeds.most = usbAbility(*abilities, static_cast<unsigned>(readUnsigned(folder + "/rx_lanes").value_or(1)));
    // A hub of USB 3 is listed twice, once for each half: the slow half is not slow because of its cable.
    const bool slowHalf = readLine(folder + "/bDeviceClass") == "09" && speeds.now && *speeds.now <= 480 * kMega;
    if (slowHalf || (speeds.most && speeds.now && *speeds.most < *speeds.now))
        speeds.most.reset();
    return speeds;
}

Links thunderboltLinks(const std::string& folder)
{
    const auto gigabits = leadingNumber(folder + "/tx_speed");
    std::error_code error;
    if (!std::filesystem::exists(folder + "/tx_speed", error))
        return {};
    Links links{true, {}, {}};
    if (const auto lanes = parseNumber<unsigned>(readLine(folder + "/tx_lanes")); gigabits && lanes && *lanes > 0 && *lanes <= kMostLanes)
        links.now = Link{"Thunderbolt", *gigabits * *lanes * kGiga / kBitsPerByte};
    return links;
}

Links driveLinks(const std::string& sys, const std::string& folder)
{
    const std::string way = wayTo(folder + "/device");
    if (way.contains("/usb")) {
        // The USB device is the nearest folder above the drive that has a number on the bus.
        std::error_code error;
        for (std::filesystem::path place = way; place.has_relative_path(); place = place.parent_path()) {
            if (!std::filesystem::exists(place / "busnum", error))
                continue;
            const UsbSpeeds speeds = usbSpeeds(place.string());
            const auto link = [](std::optional<double> bits) {
                return bits ? std::optional(Link{usbName(*bits), usbBytes(*bits)}) : std::nullopt;
            };
            return {true, link(speeds.now), link(speeds.most)};
        }
        return {};
    }
    if (way.contains("/ata"))
        return sataLinks(sys, folder + "/device");
    return way.contains("/nvme/") ? pcieLinks(folder + "/device/device") : Links{};
}

void appendLinks(std::vector<Reading>& readings, const Links& links)
{
    if (!links.present)
        return;
    const auto add = [&](MetricId speed, MetricId kind, const std::optional<Link>& link) {
        readings.push_back(Reading::maybe(speed, link ? std::optional(link->bytesPerSecond) : std::nullopt));
        readings.push_back(Reading::maybeText(kind, link ? link->kind : std::string()));
    };
    add(MetricId::LinkSpeed, MetricId::LinkSpeedKind, links.now);
    add(MetricId::LinkSpeedMax, MetricId::LinkSpeedMaxKind, links.most);
}

}  // namespace argussweep
