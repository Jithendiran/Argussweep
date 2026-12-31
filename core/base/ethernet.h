// The fastest speed a cable port offers. There is no file for it: the driver is asked, as the tool "ethtool" does it,
// and every user may ask.
#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace argussweep {

// Bits per second; nothing when the driver does not say.
[[nodiscard]] std::optional<double> ethernetTopRate(const std::string& name);

// The fastest of the speeds marked in a driver's list of supported link modes (a long row of bits).
[[nodiscard]] std::optional<double> fastestLinkMode(std::span<const std::uint32_t> supported);

}  // namespace argussweep
