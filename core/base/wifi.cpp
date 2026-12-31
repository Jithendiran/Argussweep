#include "core/base/wifi.h"

#include "core/base/unique_fd.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <linux/genetlink.h>
#include <linux/netlink.h>
#include <linux/nl80211.h>
#include <string_view>
#include <sys/socket.h>
#include <sys/time.h>
#include <vector>

namespace argussweep {
namespace {

using Bytes = std::span<const unsigned char>;
constexpr std::size_t kReplyBytes = 16 * 1024;

// Netlink's sizes are written as int arithmetic in its headers.
constexpr std::size_t kAttributeHeader = sizeof(nlattr), kMessageHeader = sizeof(nlmsghdr), kGenericHeader = sizeof(genlmsghdr);
constexpr std::size_t kAnswerStart = kMessageHeader + kGenericHeader;  // both are multiples of four: no padding between
// The length with the padding netlink puts behind every attribute.
constexpr std::size_t aligned(std::size_t length) { return (length + 3U) & ~std::size_t{3}; }

// The content of the first attribute of this type, in a list of them.
Bytes attribute(Bytes list, unsigned type)
{
    while (list.size() >= kAttributeHeader) {
        nlattr header{};
        std::memcpy(&header, list.data(), sizeof header);
        if (header.nla_len < kAttributeHeader || header.nla_len > list.size())
            break;
        if ((header.nla_type & NLA_TYPE_MASK) == type)
            return list.subspan(kAttributeHeader, header.nla_len - kAttributeHeader);
        const std::size_t step = aligned(header.nla_len);
        if (step >= list.size())
            break;
        list = list.subspan(step);
    }
    return {};
}

// The number an attribute holds; nothing when it is too short.
template <typename Number>
std::optional<Number> number(Bytes content)
{
    Number value{};
    if (content.size() < sizeof value)
        return std::nullopt;
    std::memcpy(&value, content.data(), sizeof value);
    return value;
}

// One attribute as it is sent, with the padding netlink puts behind it.
void addAttribute(std::vector<unsigned char>& list, std::uint16_t type, const void* value, std::size_t length)
{
    const nlattr header{static_cast<std::uint16_t>(kAttributeHeader + length), type};
    const std::size_t start = list.size();
    list.resize(start + aligned(header.nla_len));
    std::memcpy(list.data() + start, &header, sizeof header);
    if (length > 0)
        std::memcpy(list.data() + start + kAttributeHeader, value, length);
}

// One question. Calls `answer` with the attributes of each reply until it returns true or all is read.
template <typename Answer>
void ask(int socket, std::uint16_t family, std::uint8_t command, std::uint16_t flags, const std::vector<unsigned char>& attributes, Answer answer)
{
    struct {
        nlmsghdr header;
        genlmsghdr generic;
        std::array<char, 64> attributes;
    } request{};
    if (attributes.size() > request.attributes.size())
        return;
    std::memcpy(request.attributes.data(), attributes.data(), attributes.size());
    request.header.nlmsg_len = static_cast<std::uint32_t>(kAnswerStart + attributes.size());
    request.header.nlmsg_type = family;
    request.header.nlmsg_flags = static_cast<std::uint16_t>(NLM_F_REQUEST | flags);
    request.generic.cmd = command;
    request.generic.version = 1;
    if (::send(socket, &request, request.header.nlmsg_len, 0) != static_cast<ssize_t>(request.header.nlmsg_len))
        return;

    alignas(nlmsghdr) std::array<unsigned char, kReplyBytes> buffer;
    for (;;) {
        const ssize_t received = ::recv(socket, buffer.data(), buffer.size(), 0);
        if (received <= 0)
            return;
        Bytes left(buffer.data(), static_cast<std::size_t>(received));
        while (left.size() >= kMessageHeader) {
            nlmsghdr header{};
            std::memcpy(&header, left.data(), sizeof header);
            if (header.nlmsg_len < kMessageHeader || header.nlmsg_len > left.size())
                return;
            if (header.nlmsg_type == NLMSG_DONE || header.nlmsg_type == NLMSG_ERROR)
                return;
            if (header.nlmsg_len >= kAnswerStart)
                if (answer(left.subspan(kAnswerStart, header.nlmsg_len - kAnswerStart)))
                    return;
            if ((header.nlmsg_flags & NLM_F_MULTI) == 0)
                return;
            const std::size_t step = aligned(header.nlmsg_len);
            if (step >= left.size())
                break;
            left = left.subspan(step);
        }
    }
}

// Every attribute of a list, with its type.
template <typename Use>
void forEachAttribute(Bytes list, Use use)
{
    while (list.size() >= kAttributeHeader) {
        nlattr header{};
        std::memcpy(&header, list.data(), sizeof header);
        if (header.nla_len < kAttributeHeader || header.nla_len > list.size())
            return;
        use(static_cast<unsigned>(header.nla_type & NLA_TYPE_MASK), list.subspan(kAttributeHeader, header.nla_len - kAttributeHeader));
        const std::size_t step = aligned(header.nla_len);
        if (step >= list.size())
            return;
        list = list.subspan(step);
    }
}

constexpr double kMegabit = 1e6;

// Wi-Fi 4: one byte of the set of speeds for each antenna stream; 40 MHz wide channels when the adapter says so.
double htRate(Bytes band)
{
    const auto capabilities = number<std::uint16_t>(attribute(band, NL80211_BAND_ATTR_HT_CAPA));
    const Bytes speeds = attribute(band, NL80211_BAND_ATTR_HT_MCS_SET);
    if (!capabilities || speeds.size() < 4)
        return 0;
    unsigned streams = 0;
    while (streams < 4 && speeds[streams] != 0)
        ++streams;
    return streams * ((*capabilities & 0x2U) ? 150.0 : 72.2) * kMegabit;
}

// The streams of a map with two bits for each of eight: the highest step of each, added up. `rates`: of steps 0, 1, 2.
double streamsRate(std::uint16_t map, const std::array<double, 3>& rates)
{
    double sum = 0;
    for (unsigned stream = 0; stream < 8; ++stream)
        if (const unsigned step = (unsigned{map} >> (2 * stream)) & 3U; step < 3)
            sum += rates[step];
    return sum * kMegabit;
}

// Wi-Fi 5: 80 or 160 MHz wide, with the short pause between symbols.
double vhtRate(Bytes band)
{
    const auto capabilities = number<std::uint32_t>(attribute(band, NL80211_BAND_ATTR_VHT_CAPA));
    const auto map = number<std::uint16_t>(attribute(band, NL80211_BAND_ATTR_VHT_MCS_SET));  // what it can receive
    if (!capabilities || !map)
        return 0;
    const bool wide = (*capabilities >> 2 & 3U) != 0;
    return streamsRate(*map, wide ? std::array{650.0, 780.0, 866.7} : std::array{325.0, 390.0, 433.3});
}

// Wi-Fi 6: the widest channel the adapter has, with the shortest pause between symbols.
double heRate(Bytes data)
{
    const Bytes phy = attribute(data, NL80211_BAND_IFTYPE_ATTR_HE_CAP_PHY);
    const Bytes maps = attribute(data, NL80211_BAND_IFTYPE_ATTR_HE_CAP_MCS_SET);  // 80 MHz, then 160 MHz; receive first
    if (phy.empty() || maps.size() < 4)
        return 0;
    const unsigned widths = phy[0];
    if ((widths & 0x08U) && maps.size() >= 8)  // 160 MHz
        return streamsRate(*number<std::uint16_t>(maps.subspan(4)), {720.6, 960.8, 1201.0});
    const auto narrow = *number<std::uint16_t>(maps);
    if (widths & 0x04U)  // 80 MHz
        return streamsRate(narrow, {360.3, 480.4, 600.4});
    return streamsRate(narrow, (widths & 0x02U) ? std::array{172.1, 229.4, 286.8} : std::array{86.0, 114.7, 143.4});
}

// A line to nl80211, with its number. Invalid when Linux does not offer it.
UniqueFd openNl80211(std::uint16_t& family)
{
    UniqueFd netlink(::socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_GENERIC));
    if (!netlink)
        return netlink;
    const timeval patience{.tv_sec = 0, .tv_usec = 200'000};  // never hang a sample on a driver
    (void)::setsockopt(netlink.get(), SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof patience);
    constexpr std::string_view kName = NL80211_GENL_NAME;
    std::vector<unsigned char> question;
    addAttribute(question, CTRL_ATTR_FAMILY_NAME, kName.data(), kName.size() + 1);
    std::optional<std::uint16_t> found;
    ask(netlink.get(), GENL_ID_CTRL, CTRL_CMD_GETFAMILY, 0, question, [&](Bytes attributes) {
        found = number<std::uint16_t>(attribute(attributes, CTRL_ATTR_FAMILY_ID));
        return true;
    });
    if (!found)
        return {};
    family = *found;
    return netlink;
}

}  // namespace

std::optional<double> stationBitRate(Bytes attributes, bool received)
{
    constexpr double kUnit = 100'000;  // the kernel counts in 100 kbit/s
    const Bytes rate = attribute(attribute(attributes, NL80211_ATTR_STA_INFO), received ? NL80211_STA_INFO_RX_BITRATE : NL80211_STA_INFO_TX_BITRATE);
    std::uint32_t tenths = number<std::uint32_t>(attribute(rate, NL80211_RATE_INFO_BITRATE32)).value_or(0);
    if (tenths == 0)
        tenths = number<std::uint16_t>(attribute(rate, NL80211_RATE_INFO_BITRATE)).value_or(0);
    return tenths == 0 ? std::nullopt : std::optional(tenths * kUnit);
}

WifiRates wifiBitRates(unsigned interfaceIndex)
{
    std::uint16_t family = 0;
    const UniqueFd netlink = openNl80211(family);
    WifiRates rates;
    if (!netlink)
        return rates;
    std::vector<unsigned char> question;
    const std::uint32_t index = interfaceIndex;
    addAttribute(question, NL80211_ATTR_IFINDEX, &index, sizeof index);
    ask(netlink.get(), family, NL80211_CMD_GET_STATION, NLM_F_DUMP, question, [&](Bytes attributes) {
        if (!rates.send)
            rates.send = stationBitRate(attributes);
        if (!rates.receive)
            rates.receive = stationBitRate(attributes, true);
        return false;  // read to the end of the list
    });
    return rates;
}

void addWifiAbility(Bytes attributes, WifiAbility& ability)
{
    // Each band of the adapter (2.4, 5, 6 GHz) is a list of its own, told apart by its number.
    forEachAttribute(attribute(attributes, NL80211_ATTR_WIPHY_BANDS), [&](unsigned, Bytes band) {
        ability.bitsPerSecond = std::max({ability.bitsPerSecond, htRate(band), vhtRate(band)});
        forEachAttribute(attribute(band, NL80211_BAND_ATTR_IFTYPE_DATA), [&](unsigned, Bytes data) {
            // Abilities differ by what the adapter is used as: only as a client of an access point counts.
            const Bytes types = attribute(data, NL80211_BAND_IFTYPE_ATTR_IFTYPES);
            bool station = false;
            forEachAttribute(types, [&](unsigned type, Bytes) { station = station || type == NL80211_IFTYPE_STATION; });
            if (!station)
                return;
            ability.newer = ability.newer || !attribute(data, NL80211_BAND_IFTYPE_ATTR_EHT_CAP_PHY).empty();
            ability.bitsPerSecond = std::max(ability.bitsPerSecond, heRate(data));
        });
    });
}

std::optional<double> wifiTopRate(unsigned wiphy)
{
    std::uint16_t family = 0;
    const UniqueFd netlink = openNl80211(family);
    if (!netlink)
        return std::nullopt;
    std::vector<unsigned char> question;
    const std::uint32_t index = wiphy;
    addAttribute(question, NL80211_ATTR_WIPHY, &index, sizeof index);
    // The whole description does not fit in one message: without this, the newer abilities are left out.
    addAttribute(question, NL80211_ATTR_SPLIT_WIPHY_DUMP, nullptr, 0);
    WifiAbility ability;
    ask(netlink.get(), family, NL80211_CMD_GET_WIPHY, NLM_F_DUMP, question, [&](Bytes attributes) {
        addWifiAbility(attributes, ability);
        return false;
    });
    return ability.newer || ability.bitsPerSecond <= 0 ? std::nullopt : std::optional(ability.bitsPerSecond);
}

}  // namespace argussweep
