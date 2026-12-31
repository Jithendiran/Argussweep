// What the Bluetooth service of Linux (BlueZ) says, turned into devices. No D-Bus here: tests can fill in the objects.
#pragma once
#include "core/base/bluetooth.h"
#include "core/base/rate.h"
#include "core/collector.h"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace argussweep {

// The properties of one interface of one BlueZ object that this program can use.
struct BluezObject {
    using Value = std::variant<bool, std::uint64_t, std::string, std::vector<std::string>, std::vector<std::uint8_t>>;
    std::string path;       // "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF"
    std::string interface;  // "org.bluez.Device1"
    std::map<std::string, Value, std::less<>> properties;

    // The property when it is there and has this type, else a default value.
    template <typename T>
    [[nodiscard]] T get(std::string_view key) const
    {
        const auto found = properties.find(key);
        const T* const value = found == properties.end() ? nullptr : std::get_if<T>(&found->second);
        return value != nullptr ? *value : T{};
    }
};

// The devices this computer knows, connected ones first, and the adapters. Traffic is not filled in.
[[nodiscard]] std::vector<Device> bluetoothDevices(const std::vector<BluezObject>& objects);

// The four traffic readings of one adapter.
class BluetoothTraffic {
public:
    // The readings from the present counters. Without counters they are missing, not 0.
    [[nodiscard]] std::vector<Reading> update(const std::optional<BluetoothCounters>& counters, double nowSeconds);

private:
    CounterRate receive_, send_;
};

// The kind of an adapter's device; its id is this, a colon and "hci0".
inline constexpr std::string_view kBluetoothAdapter = "bluetooth-adapter";

}  // namespace argussweep
