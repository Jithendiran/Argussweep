// The speeds of Wi-Fi. There is no file for them: Linux answers over nl80211, to every user.
#pragma once
#include <cstddef>
#include <optional>
#include <span>

namespace argussweep {

// Bits per second to and from the access point; nothing when the adapter is not connected or does not say.
struct WifiRates {
    std::optional<double> send, receive;
};
// The send and receive rates to the access point of the Wi-Fi interface with this index, asked over nl80211.
[[nodiscard]] WifiRates wifiBitRates(unsigned interfaceIndex);

// The transmit or receive rate in the attributes of one "station" answer. Never reads outside `attributes`.
[[nodiscard]] std::optional<double> stationBitRate(std::span<const unsigned char> attributes, bool received = false);

// The fastest rate an adapter's own abilities allow, gathered from the parts of the answer about it.
struct WifiAbility {
    double bitsPerSecond = 0;  // 0: nothing said
    bool newer = false;        // it has abilities of a newer Wi-Fi than this program works out
};
// Takes in one part of an answer about an adapter. Never reads outside `attributes`.
void addWifiAbility(std::span<const unsigned char> attributes, WifiAbility& ability);
// `wiphy`: the adapter's number, in the file phy80211/index. Nothing for Wi-Fi 7: its rates are not worked out.
[[nodiscard]] std::optional<double> wifiTopRate(unsigned wiphy);

}  // namespace argussweep
