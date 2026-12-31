#include "core/process/sockets.h"

#include "core/base/unique_fd.h"

#include <algorithm>
#include <arpa/inet.h>
#include <array>
#include <cstring>
#include <ifaddrs.h>
#include <memory>
#include <net/if.h>
#include <net/if_arp.h>
#include <linux/inet_diag.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <linux/sock_diag.h>
#include <linux/tcp.h>
#include <map>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>

namespace argussweep {
namespace {

constexpr std::uint8_t kEstablished = 1;  // the kernel's TCP_ESTABLISHED; connected UDP sockets have it too
constexpr std::uint32_t kAllStates = 0xffffffffU;
constexpr std::size_t kReplyBytes = 32 * 1024;
constexpr std::uint64_t kEthernetHeader = 14, kIpv4Header = 20, kIpv6Header = 40, kTcpHeader = 20, kTimestamps = 12;

struct Request {
    nlmsghdr header;
    inet_diag_req_v2 body;
};

// Whether an address is this computer itself: such traffic uses no adapter.
bool isLoopback(std::uint8_t family, const std::uint32_t* address)
{
    constexpr std::uint32_t kLoopbackNet = 127;
    if (family == AF_INET)
        return ntohl(address[0]) >> 24U == kLoopbackNet;
    in6_addr v6;
    std::memcpy(&v6, address, sizeof v6);
    return IN6_IS_ADDR_LOOPBACK(&v6) || (IN6_IS_ADDR_V4MAPPED(&v6) && ntohl(address[3]) >> 24U == kLoopbackNet);
}

// An address of zeros: the socket listens on every adapter.
bool isEmpty(const std::uint32_t* address) { return std::all_of(address, address + 4, [](std::uint32_t word) { return word == 0; }); }

// An address of this computer, in the form the socket list uses: IPv4 fills the first four bytes.
struct OwnAddress {
    std::array<std::uint8_t, 16> bytes{};
    std::string adapter;
};

// Whether an adapter puts Ethernet headers before each packet, as cables and Wi-Fi do; most VPN adapters do not.
bool hasEthernetHeader(const std::string& adapter)
{
    ifreq request{};
    adapter.copy(request.ifr_name, IF_NAMESIZE - 1);
    const UniqueFd any(::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0));  // any socket may ask this
    return any && ::ioctl(any.get(), SIOCGIFHWADDR, &request) == 0 && request.ifr_hwaddr.sa_family == ARPHRD_ETHER;
}

// The addresses of this computer and the adapter of each.
std::vector<OwnAddress> readOwnAddresses()
{
    std::vector<OwnAddress> out;
    ifaddrs* raw = nullptr;
    if (::getifaddrs(&raw) != 0)
        return out;
    const std::unique_ptr<ifaddrs, decltype(&::freeifaddrs)> list(raw, &::freeifaddrs);
    for (const ifaddrs* item = list.get(); item != nullptr; item = item->ifa_next) {
        if (item->ifa_addr == nullptr)
            continue;
        OwnAddress own{.bytes = {}, .adapter = item->ifa_name};
        if (item->ifa_addr->sa_family == AF_INET)
            std::memcpy(own.bytes.data(), &reinterpret_cast<const sockaddr_in*>(item->ifa_addr)->sin_addr, sizeof(in_addr));
        else if (item->ifa_addr->sa_family == AF_INET6)
            std::memcpy(own.bytes.data(), &reinterpret_cast<const sockaddr_in6*>(item->ifa_addr)->sin6_addr, sizeof(in6_addr));
        else
            continue;
        out.push_back(std::move(own));
    }
    return out;
}

// The adapter of a socket: the one it was bound to, or the one that owns its address on this side.
std::string adapterOf(const inet_diag_msg& message, const std::vector<OwnAddress>& own)
{
    if (message.id.idiag_if != 0) {
        std::array<char, IF_NAMESIZE> name{};
        if (::if_indextoname(message.id.idiag_if, name.data()) != nullptr)
            return name.data();
    }
    std::array<std::uint8_t, 16> address{};
    std::memcpy(address.data(), message.id.idiag_src, address.size());
    in6_addr v6;
    std::memcpy(&v6, address.data(), sizeof v6);
    // An IPv4 connection of an IPv6 socket: compare its IPv4 part.
    if (message.idiag_family == AF_INET6 && IN6_IS_ADDR_V4MAPPED(&v6)) {
        std::copy_n(address.begin() + 12, 4, address.begin());
        std::fill(address.begin() + 4, address.end(), std::uint8_t{0});
    }
    if (std::ranges::all_of(address, [](std::uint8_t byte) { return byte == 0; }))
        return {};  // listens on every adapter
    const auto found = std::ranges::find(own, address, &OwnAddress::bytes);
    return found == own.end() ? std::string() : found->adapter;
}

// The byte counters inside a TCP answer: a list of attributes follows the fixed part. The counters' structure grows
// with every kernel, so only what is there is read.
void readCounters(const char* message, std::size_t length, bool ipv6, bool ethernet, SocketSample& sample)
{
    for (std::size_t at = NLMSG_ALIGN(sizeof(inet_diag_msg)); at + sizeof(rtattr) <= length;) {
        rtattr item{};
        std::memcpy(&item, message + at, sizeof item);
        if (item.rta_len < sizeof item || item.rta_len > length - at)
            return;
        if (item.rta_type == INET_DIAG_INFO) {
            tcp_info info{};
            std::memcpy(&info, message + at + sizeof item, std::min<std::size_t>(sizeof info, item.rta_len - sizeof item));
            const bool timestamps = (info.tcpi_options & TCPI_OPT_TIMESTAMPS) != 0;
            sample.received = bytesOnAdapter(info.tcpi_bytes_received, info.tcpi_segs_in, ipv6, timestamps, ethernet);
            sample.sent = bytesOnAdapter(info.tcpi_bytes_sent, info.tcpi_segs_out, ipv6, timestamps, ethernet);
            return;
        }
        at += RTA_ALIGN(item.rta_len);
    }
}

// Adds all sockets of one kind, such as TCP over IPv6, with their counters and their adapter.
void readKind(int netlink, std::uint8_t family, std::uint8_t protocol, const std::vector<OwnAddress>& own, std::vector<SocketSample>& out)
{
    Request request{};
    request.header.nlmsg_len = sizeof request;
    request.header.nlmsg_type = SOCK_DIAG_BY_FAMILY;
    request.header.nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP;
    request.body.sdiag_family = family;
    request.body.sdiag_protocol = protocol;
    request.body.idiag_states = kAllStates;
    request.body.idiag_ext = static_cast<std::uint8_t>(protocol == IPPROTO_TCP ? 1U << (INET_DIAG_INFO - 1U) : 0U);
    if (::send(netlink, &request, sizeof request, 0) != static_cast<ssize_t>(sizeof request))
        return;

    std::map<std::string, bool> ethernet;  // each adapter is asked once
    alignas(nlmsghdr) std::array<char, kReplyBytes> buffer;
    for (;;) {
        const ssize_t received = ::recv(netlink, buffer.data(), buffer.size(), 0);
        if (received <= 0)
            return;
        auto left = static_cast<unsigned>(received);
        for (const auto* header = reinterpret_cast<const nlmsghdr*>(buffer.data()); NLMSG_OK(header, left); header = NLMSG_NEXT(header, left)) {
            if (header->nlmsg_type == NLMSG_DONE || header->nlmsg_type == NLMSG_ERROR)
                return;
            if (header->nlmsg_type != SOCK_DIAG_BY_FAMILY || header->nlmsg_len < NLMSG_LENGTH(sizeof(inet_diag_msg)))
                continue;
            const auto* message = static_cast<const inet_diag_msg*>(NLMSG_DATA(header));
            const bool hasPeer = !isEmpty(message->id.idiag_dst);
            // The same address at both ends: a program here talking to this computer's own network address.
            const bool toItself = hasPeer && std::memcmp(message->id.idiag_src, message->id.idiag_dst, sizeof message->id.idiag_src) == 0;
            if (message->idiag_inode == 0 || toItself || isLoopback(family, message->id.idiag_src) || (hasPeer && isLoopback(family, message->id.idiag_dst)))
                continue;  // closed and waiting, or inside this computer
            SocketSample sample{.id = message->idiag_inode, .connected = hasPeer && message->idiag_state == kEstablished,
                                .adapter = adapterOf(*message, own)};
            if (protocol == IPPROTO_TCP) {
                const auto [place, isNew] = ethernet.try_emplace(sample.adapter, false);
                if (isNew)
                    place->second = hasEthernetHeader(sample.adapter);
                in6_addr v6;
                std::memcpy(&v6, message->id.idiag_src, sizeof v6);
                const bool ipv6 = family == AF_INET6 && !IN6_IS_ADDR_V4MAPPED(&v6);
                readCounters(static_cast<const char*>(NLMSG_DATA(header)), header->nlmsg_len - NLMSG_LENGTH(0), ipv6, place->second, sample);
            }
            out.push_back(sample);
        }
    }
}

}  // namespace

std::uint64_t bytesOnAdapter(std::uint64_t bytes, std::uint64_t packets, bool ipv6, bool timestamps, bool ethernet) noexcept
{
    return bytes + packets * (kTcpHeader + (ipv6 ? kIpv6Header : kIpv4Header) + (timestamps ? kTimestamps : 0) + (ethernet ? kEthernetHeader : 0));
}

std::vector<SocketSample> readSockets()
{
    std::vector<SocketSample> out;
    const UniqueFd netlink(::socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC, NETLINK_SOCK_DIAG));
    if (!netlink)
        return out;
    // Linux answers at once. The limit only makes sure that a fault can never stop the whole program.
    const timeval limit{.tv_sec = 0, .tv_usec = 200'000};
    (void)::setsockopt(netlink.get(), SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    const std::vector<OwnAddress> own = readOwnAddresses();
    for (const int family : {AF_INET, AF_INET6})
        for (const int protocol : {static_cast<int>(IPPROTO_TCP), static_cast<int>(IPPROTO_UDP)})
            readKind(netlink.get(), static_cast<std::uint8_t>(family), static_cast<std::uint8_t>(protocol), own, out);
    return out;
}

}  // namespace argussweep
