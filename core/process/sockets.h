// Connections of this computer and how much data went through them, from Linux's socket list (the source of `ss`).
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace argussweep {

struct SocketSample {
    std::uint64_t id = 0;     // the number in "socket:[12345]", which tells whose it is
    // Bytes as they pass the adapter: with the headers of every packet, answers without data, and what was sent twice. So
    // the programs add up to what the adapter counts. Linux counts them for TCP only.
    std::uint64_t received = 0, sent = 0;
    bool connected = false;   // has another computer at the other end
    std::string adapter{};    // the network adapter it goes through, e.g. "wlp12s0"; empty when Linux does not tell
};
// Bytes on the adapter, from the bytes of a connection and its number of packets. `ipv6`: longer headers. `timestamps`: a
// field most connections add to each packet. `ethernet`: the adapter (cable or Wi-Fi) adds addresses of its own.
[[nodiscard]] std::uint64_t bytesOnAdapter(std::uint64_t bytes, std::uint64_t packets, bool ipv6, bool timestamps, bool ethernet) noexcept;
using SocketReader = std::function<std::vector<SocketSample>()>;

// Every TCP and UDP socket that can reach other computers. Those inside this computer (127.0.0.1) are left out: their
// data never passes a network adapter. Empty when Linux refuses.
[[nodiscard]] std::vector<SocketSample> readSockets();

}  // namespace argussweep
