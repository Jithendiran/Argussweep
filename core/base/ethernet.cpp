#include "core/base/ethernet.h"

#include "core/base/unique_fd.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <linux/ethtool.h>
#include <linux/sockios.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

namespace argussweep {
namespace {

constexpr double kMegabit = 1e6;
constexpr unsigned kBitsInWord = 32;
constexpr int kMostWords = 127;  // the kernel's own limit

// The number of a supported mode and its speed in Mbit/s. Each speed has one mode or a few, by the kind of cable.
struct Mode {
    unsigned bit;
    unsigned megabits;
};
constexpr std::array kModes{
    Mode{ETHTOOL_LINK_MODE_10baseT_Half_BIT, 10},        Mode{ETHTOOL_LINK_MODE_10baseT_Full_BIT, 10},
    Mode{ETHTOOL_LINK_MODE_100baseT_Half_BIT, 100},      Mode{ETHTOOL_LINK_MODE_100baseT_Full_BIT, 100},
    Mode{ETHTOOL_LINK_MODE_1000baseT_Half_BIT, 1000},    Mode{ETHTOOL_LINK_MODE_1000baseT_Full_BIT, 1000},
    Mode{ETHTOOL_LINK_MODE_1000baseKX_Full_BIT, 1000},   Mode{ETHTOOL_LINK_MODE_1000baseX_Full_BIT, 1000},
    Mode{ETHTOOL_LINK_MODE_2500baseT_Full_BIT, 2500},    Mode{ETHTOOL_LINK_MODE_2500baseX_Full_BIT, 2500},
    Mode{ETHTOOL_LINK_MODE_5000baseT_Full_BIT, 5000},    Mode{ETHTOOL_LINK_MODE_10000baseT_Full_BIT, 10000},
    Mode{ETHTOOL_LINK_MODE_10000baseKR_Full_BIT, 10000}, Mode{ETHTOOL_LINK_MODE_10000baseSR_Full_BIT, 10000},
    Mode{ETHTOOL_LINK_MODE_10000baseLR_Full_BIT, 10000}, Mode{ETHTOOL_LINK_MODE_25000baseCR_Full_BIT, 25000},
    Mode{ETHTOOL_LINK_MODE_25000baseKR_Full_BIT, 25000}, Mode{ETHTOOL_LINK_MODE_25000baseSR_Full_BIT, 25000},
    Mode{ETHTOOL_LINK_MODE_40000baseKR4_Full_BIT, 40000}, Mode{ETHTOOL_LINK_MODE_40000baseCR4_Full_BIT, 40000},
    Mode{ETHTOOL_LINK_MODE_40000baseSR4_Full_BIT, 40000}, Mode{ETHTOOL_LINK_MODE_50000baseCR2_Full_BIT, 50000},
    Mode{ETHTOOL_LINK_MODE_50000baseKR_Full_BIT, 50000},  Mode{ETHTOOL_LINK_MODE_100000baseKR4_Full_BIT, 100000},
    Mode{ETHTOOL_LINK_MODE_100000baseSR4_Full_BIT, 100000}, Mode{ETHTOOL_LINK_MODE_100000baseCR4_Full_BIT, 100000},
    Mode{ETHTOOL_LINK_MODE_200000baseKR4_Full_BIT, 200000}, Mode{ETHTOOL_LINK_MODE_400000baseKR4_Full_BIT, 400000},
};

}  // namespace

std::optional<double> fastestLinkMode(std::span<const std::uint32_t> supported)
{
    unsigned fastest = 0;
    for (const Mode& mode : kModes)
        if (const std::size_t word = mode.bit / kBitsInWord; word < supported.size() && (supported[word] >> (mode.bit % kBitsInWord) & 1U))
            fastest = std::max(fastest, mode.megabits);
    return fastest == 0 ? std::nullopt : std::optional(fastest * kMegabit);
}

std::optional<double> ethernetTopRate(const std::string& name)
{
    const UniqueFd socket(::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0));
    ifreq request{};
    if (!socket || name.size() >= sizeof request.ifr_name)
        return std::nullopt;
    std::memcpy(request.ifr_name, name.data(), name.size());

    // The answer is a fixed start followed by three rows of bits, whose length the driver tells on the first question.
    constexpr std::size_t kStartWords = sizeof(ethtool_link_settings) / sizeof(std::uint32_t);
    std::array<std::uint32_t, kStartWords + 3 * kMostWords> answer{};
    ethtool_link_settings settings{};
    settings.cmd = ETHTOOL_GLINKSETTINGS;
    const auto ask = [&] {
        std::memcpy(answer.data(), &settings, sizeof settings);
        request.ifr_data = reinterpret_cast<char*>(answer.data());
        if (::ioctl(socket.get(), SIOCETHTOOL, &request) != 0)
            return false;
        std::memcpy(&settings, answer.data(), sizeof settings);
        return true;
    };
    if (!ask() || settings.link_mode_masks_nwords >= 0 || settings.link_mode_masks_nwords < -kMostWords)
        return std::nullopt;
    const int words = -settings.link_mode_masks_nwords;
    settings.link_mode_masks_nwords = static_cast<__s8>(words);
    if (!ask() || settings.link_mode_masks_nwords != words)
        return std::nullopt;
    return fastestLinkMode(std::span(answer).subspan(kStartWords, static_cast<std::size_t>(words)));  // the first row: supported
}

}  // namespace argussweep
