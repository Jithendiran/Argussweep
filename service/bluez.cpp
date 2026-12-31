#include "service/bluez.h"

#include "core/base/parse.h"

#include <algorithm>
#include <array>
#include <functional>

namespace argussweep {
namespace {

constexpr std::string_view kAdapter = "org.bluez.Adapter1", kDevice = "org.bluez.Device1", kBattery = "org.bluez.Battery1",
                           kTransport = "org.bluez.MediaTransport1";

struct Name {
    std::string_view key, text;
};

// The text for `key` in a table, or nothing.
template <std::size_t size>
std::string_view lookUp(const std::array<Name, size>& table, std::string_view key)
{
    const auto found = std::ranges::find(table, key, &Name::key);
    return found == table.end() ? std::string_view() : found->text;
}

// The icon names BlueZ gives to kinds of devices, and the short codes of this program.
constexpr std::array kTypes{
    Name{"audio-headset", "headset"},   Name{"audio-headphones", "headset"}, Name{"audio-card", "audio"},       Name{"input-mouse", "mouse"},
    Name{"input-keyboard", "keyboard"}, Name{"input-gaming", "gamepad"},     Name{"input-tablet", "input"},     Name{"phone", "phone"},
    Name{"computer", "computer"},       Name{"camera-photo", "camera"},      Name{"camera-video", "camera"},    Name{"printer", "printer"},
};

// Services by the number at the start of their long id (bluetooth.com, Assigned Numbers).
constexpr std::array kServices{
    Name{"00001105", "File transfer"},   Name{"0000110a", "Music source"},    Name{"0000110b", "Music output"},    Name{"0000110c", "Remote control"},
    Name{"0000110e", "Remote control"},  Name{"00001108", "Headset"},         Name{"00001112", "Headset"},         Name{"0000111e", "Hands-free calls"},
    Name{"0000111f", "Hands-free calls"}, Name{"00001115", "Network sharing"}, Name{"00001116", "Network sharing"}, Name{"00001117", "Network sharing"},
    Name{"00001124", "Keyboards and mice"}, Name{"0000112f", "Phone book"},   Name{"00001132", "Messages"},        Name{"00001133", "Messages"},
    Name{"0000180a", "Device information"}, Name{"0000180f", "Battery level"},
    Name{"0000184e", "LE Audio"},        Name{"00001850", "LE Audio"},
};

// The Bluetooth version of an adapter, from the number the radio reports.
std::string version(std::uint64_t number)
{
    constexpr std::uint64_t kFirst = 6;  // 4.0
    constexpr std::array<std::string_view, 11> kVersions{"4.0", "4.1", "4.2", "5.0", "5.1", "5.2", "5.3", "5.4", "6.0", "6.1", "6.2"};
    return number < kFirst || number - kFirst >= kVersions.size() ? std::string() : std::string(kVersions[number - kFirst]);
}

// How the sound is packed. Codecs of a company are told apart by the first six bytes of the configuration.
std::string codec(const BluezObject& transport)
{
    if (!transport.properties.contains("Codec"))
        return {};
    switch (transport.get<std::uint64_t>("Codec")) {
    case 0x00: return "SBC";
    case 0x01: return "MP3";
    case 0x02: return "AAC";
    case 0x04: return "ATRAC";
    case 0x06: return "LC3";
    case 0xff: break;
    default: return {};
    }
    struct Vendor {
        std::array<std::uint8_t, 6> id;
        std::string_view name;
    };
    constexpr std::array kVendors{Vendor{{0x2d, 0x01, 0, 0, 0xaa, 0}, "LDAC"}, Vendor{{0x4f, 0, 0, 0, 0x01, 0}, "aptX"},
                                  Vendor{{0xd7, 0, 0, 0, 0x24, 0}, "aptX HD"}};
    const auto bytes = transport.get<std::vector<std::uint8_t>>("Configuration");
    for (const Vendor& vendor : kVendors)
        if (bytes.size() >= vendor.id.size() && std::equal(vendor.id.begin(), vendor.id.end(), bytes.begin()))
            return std::string(vendor.name);
    return "Codec of the maker";
}

// Every known service once, in the order BlueZ gives them.
std::string services(const std::vector<std::string>& ids)
{
    std::vector<std::string_view> names;
    std::string out;
    for (const std::string& id : ids) {
        const std::string_view name = lookUp(kServices, std::string_view(id).substr(0, 8));
        if (name.empty() || std::ranges::contains(names, name))
            continue;
        names.push_back(name);
        out.append(out.empty() ? "" : ", ").append(name);
    }
    return out;
}

// The object of this interface at `path`, or nothing.
const BluezObject* objectAt(const std::vector<BluezObject>& objects, std::string_view interface, std::string_view path)
{
    const auto found = std::ranges::find_if(objects, [&](const BluezObject& object) { return object.interface == interface && object.path == path; });
    return found == objects.end() ? nullptr : &*found;
}

// The computer's own Bluetooth radio, with the number of paired and connected devices.
Device adapter(const BluezObject& object, const std::vector<BluezObject>& objects)
{
    const std::string name = object.path.substr(object.path.rfind('/') + 1);
    std::size_t paired = 0, connected = 0;
    for (const BluezObject& other : objects)
        if (other.interface == kDevice && other.path.starts_with(object.path + "/")) {
            paired += other.get<bool>("Paired") ? 1U : 0U;
            connected += other.get<bool>("Connected") ? 1U : 0U;
        }
    const auto yes = [&](const char* key) { return object.get<bool>(key) ? "Yes" : "No"; };
    return {std::string(kBluetoothAdapter) + ":" + name, std::string(kBluetoothAdapter), "", "Bluetooth · " + cleanText(name, 32),
            {
                Reading::text(MetricId::BluetoothPower, object.get<bool>("Powered") ? "On" : "Off"),
                Reading::number(MetricId::BluetoothConnected, static_cast<double>(connected)),
                Reading::number(MetricId::BluetoothPaired, static_cast<double>(paired)),
                Reading::text(MetricId::BluetoothDiscoverable, yes("Discoverable")),
                Reading::text(MetricId::BluetoothPairable, yes("Pairable")),
                Reading::maybeText(MetricId::BluetoothVersion, version(object.get<std::uint64_t>("Version"))),
                Reading::maybeText(MetricId::BluetoothAddress, cleanText(object.get<std::string>("Address"), 32)),
                Reading::maybeText(MetricId::BluetoothServices, services(object.get<std::vector<std::string>>("UUIDs"))),
                Reading::text(MetricId::DeviceType, "bluetooth"),
            }};
}

// A paired device: what it is, whether it is connected, its battery and how its sound is sent.
Device knownDevice(const BluezObject& object, const std::vector<BluezObject>& objects)
{
    const bool connected = object.get<bool>("Connected");
    std::string name = cleanText(object.get<std::string>("Alias"), 128);
    if (name.empty())
        name = "Bluetooth device";
    const std::string_view type = lookUp(kTypes, object.get<std::string>("Icon"));
    std::string profile, codecName;
    for (const BluezObject& other : objects)
        if (other.interface == kTransport && other.get<std::string>("Device") == object.path) {
            profile = services({other.get<std::string>("UUID")});
            codecName = codec(other);
        }
    const BluezObject* const battery = objectAt(objects, kBattery, object.path);
    // The path contains the device's address, which is nobody else's business: a number made from it is as good.
    return {"bluetooth:" + std::to_string(std::hash<std::string_view>{}(object.path)), connected ? "bluetooth" : "bluetooth-paired",
            std::string(kBluetoothAdapter) + ":" + object.get<std::string>("Adapter").substr(object.get<std::string>("Adapter").rfind('/') + 1), std::move(name),
            {
                Reading::text(MetricId::DeviceType, type.empty() ? "bluetooth-device" : std::string(type)),
                Reading::text(MetricId::BluetoothState, connected ? "Connected" : "Not connected"),
                Reading::maybeText(MetricId::BluetoothProfile, std::move(profile)),
                Reading::maybeText(MetricId::BluetoothCodec, std::move(codecName)),
                Reading::maybe(MetricId::BatteryCharge, battery != nullptr && battery->properties.contains("Percentage")
                                                            ? std::optional(battery->get<std::uint64_t>("Percentage"))
                                                            : std::nullopt),
            }};
}

}  // namespace

std::vector<Device> bluetoothDevices(const std::vector<BluezObject>& objects)
{
    std::vector<Device> out;
    for (const BluezObject& object : objects)
        if (object.interface == kAdapter)
            out.push_back(adapter(object, objects));
    const auto adapters = std::ssize(out);
    // Found nearby but never paired: not a device of this computer.
    for (const BluezObject& object : objects)
        if (object.interface == kDevice && (object.get<bool>("Paired") || object.get<bool>("Connected")))
            out.push_back(knownDevice(object, objects));
    std::ranges::stable_partition(out.begin() + adapters, out.end(), [](const Device& device) { return device.kind == "bluetooth"; });
    return out;
}

std::vector<Reading> BluetoothTraffic::update(const std::optional<BluetoothCounters>& counters, double nowSeconds)
{
    const Status why = counters ? Status::Waiting : Status::Unsupported;
    const auto received = counters ? std::optional(counters->received) : std::nullopt, sent = counters ? std::optional(counters->sent) : std::nullopt;
    return {
        Reading::maybe(MetricId::BluetoothReceiveRate, received ? receive_.update(*received, nowSeconds) : std::nullopt, why),
        Reading::maybe(MetricId::BluetoothSendRate, sent ? send_.update(*sent, nowSeconds) : std::nullopt, why),
        Reading::maybe(MetricId::BluetoothReceiveTotal, received),
        Reading::maybe(MetricId::BluetoothSendTotal, sent),
    };
}

}  // namespace argussweep
