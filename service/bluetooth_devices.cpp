#include "service/bluetooth_devices.h"

#include "core/base/parse.h"
#include "core/collectors/common.h"

#include <cstring>
#include <set>

namespace argussweep {
namespace {

constexpr double kRefreshSeconds = 3.0;
constexpr std::size_t kMostObjects = 1000, kMostItems = 100;  // far more than any computer has: another program fills these lists

// The value inside a variant, when it is of a type that is used; else it is skipped.
std::optional<BluezObject::Value> readValue(sd_bus_message* reply)
{
    const char* contents = nullptr;
    char type = 0;
    check(sd_bus_message_peek_type(reply, &type, &contents), "Bluetooth value");
    const std::string_view kind(contents != nullptr ? contents : "");
    if (kind != "b" && kind != "y" && kind != "q" && kind != "u" && kind != "s" && kind != "o" && kind != "as" && kind != "ay") {
        check(sd_bus_message_skip(reply, "v"), "Bluetooth value");
        return std::nullopt;
    }
    check(sd_bus_message_enter_container(reply, SD_BUS_TYPE_VARIANT, contents), "Bluetooth value");
    BluezObject::Value value;
    if (kind == "b") {
        int yes = 0;
        check(sd_bus_message_read(reply, "b", &yes), "Bluetooth value");
        value = yes != 0;
    } else if (kind == "y") {
        std::uint8_t number = 0;
        check(sd_bus_message_read(reply, "y", &number), "Bluetooth value");
        value = std::uint64_t{number};
    } else if (kind == "q") {
        std::uint16_t number = 0;
        check(sd_bus_message_read(reply, "q", &number), "Bluetooth value");
        value = std::uint64_t{number};
    } else if (kind == "u") {
        std::uint32_t number = 0;
        check(sd_bus_message_read(reply, "u", &number), "Bluetooth value");
        value = std::uint64_t{number};
    } else if (kind == "ay") {
        const void* bytes = nullptr;
        std::size_t size = 0;
        check(sd_bus_message_read_array(reply, SD_BUS_TYPE_BYTE, &bytes, &size), "Bluetooth value");
        const auto* const first = static_cast<const std::uint8_t*>(bytes);
        value = size == 0 ? std::vector<std::uint8_t>() : std::vector<std::uint8_t>(first, first + std::min(size, kMostItems));
    } else if (kind == "as") {
        std::vector<std::string> texts;
        check(sd_bus_message_enter_container(reply, SD_BUS_TYPE_ARRAY, "s"), "Bluetooth value");
        const char* text = nullptr;
        while (check(sd_bus_message_read(reply, "s", &text), "Bluetooth value") > 0)
            if (texts.size() < kMostItems)
                texts.emplace_back(text);
        check(sd_bus_message_exit_container(reply), "Bluetooth value");
        value = std::move(texts);
    } else {
        const char* text = nullptr;
        check(sd_bus_message_read_basic(reply, kind.front(), &text), "Bluetooth value");
        value = std::string(text);
    }
    check(sd_bus_message_exit_container(reply), "Bluetooth value");
    return value;
}

// a{sv}: the properties of one interface.
void readProperties(sd_bus_message* reply, BluezObject& object)
{
    check(sd_bus_message_enter_container(reply, SD_BUS_TYPE_ARRAY, "{sv}"), "Bluetooth properties");
    while (check(sd_bus_message_enter_container(reply, SD_BUS_TYPE_DICT_ENTRY, "sv"), "Bluetooth property") > 0) {
        const char* name = nullptr;
        check(sd_bus_message_read(reply, "s", &name), "Bluetooth property");
        const std::string key(name);
        if (auto value = readValue(reply))
            object.properties.insert_or_assign(key, std::move(*value));
        check(sd_bus_message_exit_container(reply), "Bluetooth property");
    }
    check(sd_bus_message_exit_container(reply), "Bluetooth properties");
}

// a{oa{sa{sv}}}: every object with all its interfaces.
std::vector<BluezObject> readObjects(sd_bus_message* reply)
{
    std::vector<BluezObject> objects;
    check(sd_bus_message_enter_container(reply, SD_BUS_TYPE_ARRAY, "{oa{sa{sv}}}"), "Bluetooth objects");
    while (check(sd_bus_message_enter_container(reply, SD_BUS_TYPE_DICT_ENTRY, "oa{sa{sv}}"), "Bluetooth object") > 0) {
        const char* path = nullptr;
        check(sd_bus_message_read(reply, "o", &path), "Bluetooth object");
        check(sd_bus_message_enter_container(reply, SD_BUS_TYPE_ARRAY, "{sa{sv}}"), "Bluetooth interfaces");
        while (check(sd_bus_message_enter_container(reply, SD_BUS_TYPE_DICT_ENTRY, "sa{sv}"), "Bluetooth interface") > 0) {
            const char* interface = nullptr;
            check(sd_bus_message_read(reply, "s", &interface), "Bluetooth interface");
            if (std::string_view(interface).starts_with("org.bluez.") && objects.size() < kMostObjects)
                readProperties(reply, objects.emplace_back(BluezObject{path, interface, {}}));
            else
                check(sd_bus_message_skip(reply, "a{sv}"), "Bluetooth interface");
            check(sd_bus_message_exit_container(reply), "Bluetooth interface");
        }
        check(sd_bus_message_exit_container(reply), "Bluetooth interfaces");
        check(sd_bus_message_exit_container(reply), "Bluetooth object");
    }
    check(sd_bus_message_exit_container(reply), "Bluetooth objects");
    return objects;
}

}  // namespace

std::vector<Device> BluetoothDevices::collect(double nowSeconds)
{
    if (nowSeconds >= nextRequest_) {
        nextRequest_ = nowSeconds + kRefreshSeconds;
        if (bus_ || connect())
            request();
    }
    // Without this, "not answered yet" would look the same as "no Bluetooth".
    if (pending_ && !answered_)
        return {{"bluetooth:status", "bluetooth-status", "", "", {Reading::missing(MetricId::BluetoothState, Status::Waiting)}}};
    std::vector<Device> out = devices_;
    std::set<std::string> seen;
    for (Device& device : out) {
        if (device.kind != kBluetoothAdapter)
            continue;
        seen.insert(device.id);
        const std::string_view number = std::string_view(device.id).substr(kBluetoothAdapter.size() + 1);
        const auto index = number.starts_with("hci") ? parseNumber<std::uint16_t>(number.substr(3)) : std::nullopt;
        const auto traffic = traffic_[device.id].update(index ? bluetoothCounters(*index) : std::nullopt, nowSeconds);
        device.readings.insert(device.readings.end(), traffic.begin(), traffic.end());
    }
    forgetMissing(traffic_, seen);
    return out;
}

// Opens a connection of its own: the answers come while the event loop has nothing better to do.
bool BluetoothDevices::connect()
{
    sd_bus* raw = nullptr;
    if (sd_bus_open_system(&raw) < 0)
        return false;
    bus_.reset(raw);
    if (sd_bus_attach_event(raw, event_, SD_EVENT_PRIORITY_IDLE) < 0)
        bus_.reset();
    return bus_ != nullptr;
}

void BluetoothDevices::request()
{
    if (pending_)
        return;
    sd_bus_message* raw = nullptr;
    if (sd_bus_message_new_method_call(bus_.get(), &raw, "org.bluez", "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects") < 0)
        return;
    const MessagePtr call(raw);
    // Looking must not start the Bluetooth service of a computer that does not use it.
    if (sd_bus_message_set_auto_start(raw, 0) < 0)
        return;
    sd_bus_slot* slot = nullptr;
    if (sd_bus_call_async(bus_.get(), &slot, raw, &BluetoothDevices::received, this, 0) >= 0)
        pending_.reset(slot);
}

void BluetoothDevices::rest() noexcept
{
    pending_.reset();
    bus_.reset();
    devices_.clear();
    traffic_.clear();
    nextRequest_ = 0;
    answered_ = false;
}

int BluetoothDevices::received(sd_bus_message* reply, void* data, sd_bus_error* error)
{
    auto& self = *static_cast<BluetoothDevices*>(data);
    self.pending_.reset();
    self.answered_ = true;
    if (sd_bus_message_is_method_error(reply, nullptr) > 0 || sd_bus_message_has_signature(reply, "a{oa{sa{sv}}}") <= 0) {
        self.devices_.clear();
        return 0;
    }
    return guarded(reply, error, [&] {
        self.devices_ = bluetoothDevices(readObjects(reply));
        return 0;
    });
}

}  // namespace argussweep
