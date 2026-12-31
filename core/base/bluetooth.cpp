#include "core/base/bluetooth.h"

#include "core/base/unique_fd.h"

#include <array>
#include <cstddef>
#include <sys/ioctl.h>
#include <sys/socket.h>

namespace argussweep {
namespace {

constexpr int kHciProtocol = 1;  // BTPROTO_HCI

// struct hci_dev_info of the kernel (include/net/bluetooth/hci_sock.h). Linux has no public header for it.
struct AdapterInfo {
    std::uint16_t index;
    std::array<char, 8> name;
    std::array<std::uint8_t, 6> address;
    std::uint32_t flags;
    std::uint8_t type;
    std::array<std::uint8_t, 8> features;
    std::uint32_t packetTypes, linkPolicy, linkMode;
    std::uint16_t aclSize, aclPackets, scoSize, scoPackets;
    std::array<std::uint32_t, 8> packets;  // errors and packets of each kind
    std::uint32_t received, sent;          // bytes
};
static_assert(offsetof(AdapterInfo, received) == 84 && sizeof(AdapterInfo) == 92, "must match the kernel's structure");

constexpr unsigned long kGetInfo = _IOR('H', 211, int);  // HCIGETDEVINFO

}  // namespace

std::optional<BluetoothCounters> bluetoothCounters(std::uint16_t index)
{
    const UniqueFd socket(::socket(AF_BLUETOOTH, SOCK_RAW | SOCK_CLOEXEC, kHciProtocol));
    if (!socket)
        return std::nullopt;
    AdapterInfo info{};
    info.index = index;
    if (::ioctl(socket.get(), kGetInfo, &info) != 0)
        return std::nullopt;
    return BluetoothCounters{info.received, info.sent};
}

}  // namespace argussweep
