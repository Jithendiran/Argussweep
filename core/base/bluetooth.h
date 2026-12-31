// How much data went through a Bluetooth adapter. There is no file for it: Linux answers over a Bluetooth socket, to every user.
#pragma once
#include <cstdint>
#include <optional>

namespace argussweep {

struct BluetoothCounters {
    std::uint64_t received = 0, sent = 0;  // bytes since the adapter was started; Linux starts again at 0 after 4 GiB
};

// Of the adapter "hci<index>"; nothing when there is none, or when this program may not ask.
[[nodiscard]] std::optional<BluetoothCounters> bluetoothCounters(std::uint16_t index);

}  // namespace argussweep
