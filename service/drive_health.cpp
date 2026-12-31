#include "service/drive_health.h"

#include "core/base/parse.h"

#include <algorithm>
#include <utility>

namespace argussweep {
namespace {

constexpr double kRefreshSeconds = 60.0;  // health changes slowly, and UDisks2 asks the drives only now and then
constexpr char kService[] = "org.freedesktop.UDisks2";
constexpr std::string_view kBlockPath = "/org/freedesktop/UDisks2/block_devices/";

struct Value {
    double number = 0;
    std::string text;
    std::vector<std::string> list;
};
using Properties = std::map<std::string, Value, std::less<>>;

// Reads one number of a message, whatever its type is.
template <typename Number>
double readNumber(sd_bus_message* message, char type)
{
    Number number{};
    check(sd_bus_message_read_basic(message, type, &number), "drive number");
    return static_cast<double>(number);
}

// The simple values of an a{sv}; anything else is passed over.
Properties readProperties(sd_bus_message* message)
{
    Properties out;
    check(sd_bus_message_enter_container(message, 'a', "{sv}"), "drive properties");
    while (check(sd_bus_message_enter_container(message, 'e', "sv"), "drive property") > 0) {
        const char* name = nullptr;
        check(sd_bus_message_read(message, "s", &name), "drive key");
        char type = 0;
        const char* contents = nullptr;
        check(sd_bus_message_peek_type(message, &type, &contents), "drive value");
        const std::string_view kind = contents == nullptr ? std::string_view() : contents;
        if (kind == "b" || kind == "y" || kind == "q" || kind == "i" || kind == "u" || kind == "x" || kind == "t" || kind == "d"
            || kind == "s" || kind == "o" || kind == "as") {
            check(sd_bus_message_enter_container(message, 'v', contents), "drive value");
            Value& value = out[name];
            switch (kind.front()) {
            case 'b': value.number = readNumber<int>(message, 'b'); break;
            case 'y': value.number = readNumber<std::uint8_t>(message, 'y'); break;
            case 'q': value.number = readNumber<std::uint16_t>(message, 'q'); break;
            case 'i': value.number = readNumber<std::int32_t>(message, 'i'); break;
            case 'u': value.number = readNumber<std::uint32_t>(message, 'u'); break;
            case 'x': value.number = readNumber<std::int64_t>(message, 'x'); break;
            case 't': value.number = readNumber<std::uint64_t>(message, 't'); break;
            case 'd': check(sd_bus_message_read_basic(message, 'd', &value.number), "drive number"); break;
            case 'a': {
                check(sd_bus_message_enter_container(message, 'a', "s"), "drive list");
                const char* item = nullptr;
                while (check(sd_bus_message_read(message, "s", &item), "drive list") > 0)
                    value.list.emplace_back(item);
                check(sd_bus_message_exit_container(message), "drive list");
                break;
            }
            default: {
                const char* text = nullptr;
                check(sd_bus_message_read_basic(message, kind.front(), &text), "drive text");
                value.text = text;
            }
            }
            check(sd_bus_message_exit_container(message), "drive value");
        } else {
            check(sd_bus_message_skip(message, "v"), "drive unused value");
        }
        check(sd_bus_message_exit_container(message), "drive property");
    }
    check(sd_bus_message_exit_container(message), "drive properties");
    return out;
}

const Value* find(const Properties& properties, std::string_view name)
{
    const auto found = properties.find(name);
    return found == properties.end() ? nullptr : &found->second;
}

// UDisks2 writes -1 (or 0) for "the drive did not say".
std::optional<std::uint64_t> counted(const Properties& properties, std::string_view name, bool zeroMeansUnknown = false)
{
    const Value* const value = find(properties, name);
    if (value == nullptr || value->number < 0 || (zeroMeansUnknown && value->number == 0))
        return std::nullopt;
    return static_cast<std::uint64_t>(value->number);
}

// What the drive object itself says; the drive's table of values comes separately.
void smartOf(const Properties& properties, bool nvme, DriveSmart& smart)
{
    constexpr double kZeroCelsius = 273.15;
    smart.nvme = nvme;
    if (const Value* const value = find(properties, "SmartTemperature"); value != nullptr && value->number > 0)
        smart.celsius = value->number - kZeroCelsius;
    if (const Value* const value = find(properties, "SmartSelftestStatus"))
        smart.selfTest = value->text;
    if (nvme) {
        if (const auto hours = counted(properties, "SmartPowerOnHours", true))
            smart.powerOnSeconds = *hours * 3600;
        if (const Value* const value = find(properties, "SmartCriticalWarning"))
            smart.warnings = value->list;
    } else {
        smart.failing = find(properties, "SmartFailing") != nullptr && find(properties, "SmartFailing")->number != 0;
        smart.attributesFailing = counted(properties, "SmartNumAttributesFailing");
        smart.badSectors = counted(properties, "SmartNumBadSectors");
        smart.powerOnSeconds = counted(properties, "SmartPowerOnSeconds", true);
    }
}

// "reallocated-sector-count" and "avail_spare" as words.
std::string inWords(std::string_view name)
{
    std::string out = cleanText(std::string(name), 64);
    std::ranges::replace(out, '-', ' ');
    std::ranges::replace(out, '_', ' ');
    if (!out.empty() && out.front() >= 'a' && out.front() <= 'z')
        out.front() = static_cast<char>(out.front() - 'a' + 'A');
    return out;
}

}  // namespace

DriveHealth::DriveHealth(sd_event* event) : event_(event)
{
    ask();
}

void DriveHealth::ask()
{
    if (!bus_) {
        sd_bus* raw = nullptr;
        if (sd_bus_open_system(&raw) < 0)
            return;
        bus_.reset(raw);
        if (sd_bus_attach_event(raw, event_, SD_EVENT_PRIORITY_IDLE) < 0) {
            bus_.reset();
            return;
        }
    }
    sd_bus_slot* slot = nullptr;
    if (sd_bus_call_method_async(bus_.get(), &slot, kService, "/org/freedesktop/UDisks2", "org.freedesktop.DBus.ObjectManager",
                                 "GetManagedObjects", &DriveHealth::listed, this, nullptr) >= 0)
        pending_.reset(slot);
}

std::vector<Device> DriveHealth::collect(double nowSeconds)
{
    if (nowSeconds >= nextRequest_ && !pending_) {
        nextRequest_ = nowSeconds + kRefreshSeconds;
        ask();
    }
    std::vector<Device> out;
    for (const auto& [name, drive] : drives_) {
        out.push_back(driveHealth(name, drive.smart));
        for (Device& value : driveValues(name, drive.smart))
            out.push_back(std::move(value));
    }
    return out;
}

void DriveHealth::rest() noexcept
{
    pending_.reset();
    for (auto& [name, drive] : drives_)
        drive.details.reset();
    bus_.reset();
    nextRequest_ = 0;
}

int DriveHealth::listed(sd_bus_message* reply, void* data, sd_bus_error* error)
{
    auto& self = *static_cast<DriveHealth*>(data);
    self.pending_.reset();
    if (sd_bus_message_is_method_error(reply, nullptr) > 0) {
        self.drives_.clear();
        return 0;
    }
    return guarded(reply, error, [&] {
        if (sd_bus_message_has_signature(reply, "a{oa{sa{sv}}}") <= 0)
            return 0;
        std::map<std::string, std::string> names;                   // drive object -> kernel name
        std::map<std::string, std::pair<bool, Properties>> drives;  // drive object -> NVMe?, what it says
        std::map<std::string, std::string> firmware, models;
        check(sd_bus_message_enter_container(reply, 'a', "{oa{sa{sv}}}"), "drive objects");
        while (check(sd_bus_message_enter_container(reply, 'e', "oa{sa{sv}}"), "drive object") > 0) {
            const char* path = nullptr;
            check(sd_bus_message_read(reply, "o", &path), "drive path");
            std::string drive;
            bool partition = false;
            check(sd_bus_message_enter_container(reply, 'a', "{sa{sv}}"), "drive interfaces");
            while (check(sd_bus_message_enter_container(reply, 'e', "sa{sv}"), "drive interface") > 0) {
                const char* interface = nullptr;
                check(sd_bus_message_read(reply, "s", &interface), "drive interface");
                const std::string_view what(interface);
                Properties properties = readProperties(reply);
                if (what == "org.freedesktop.UDisks2.Block") {
                    if (const Value* const value = find(properties, "Drive"))
                        drive = value->text;
                } else if (what == "org.freedesktop.UDisks2.Drive") {
                    if (const Value* const value = find(properties, "Revision"))
                        firmware[path] = cleanText(value->text, 32);
                    if (const Value* const value = find(properties, "Model"))
                        models[path] = cleanText(value->text, 128);
                } else if (what == "org.freedesktop.UDisks2.Partition") {
                    partition = true;
                } else if (what == "org.freedesktop.UDisks2.Drive.Ata") {
                    const Value* const enabled = find(properties, "SmartEnabled");
                    if (enabled != nullptr && enabled->number != 0)
                        drives[path] = {false, std::move(properties)};
                } else if (what == "org.freedesktop.UDisks2.NVMe.Controller") {
                    drives[path] = {true, std::move(properties)};
                }
                check(sd_bus_message_exit_container(reply), "drive interface");
            }
            check(sd_bus_message_exit_container(reply), "drive interfaces");
            check(sd_bus_message_exit_container(reply), "drive object");
            const std::string_view object(path);
            if (object.starts_with(kBlockPath) && !partition && drive.size() > 1)
                names[drive] = object.substr(kBlockPath.size());
        }
        check(sd_bus_message_exit_container(reply), "drive objects");

        std::map<std::string, Drive> before = std::exchange(self.drives_, {});
        for (const auto& [object, said] : drives) {
            const auto name = names.find(object);
            if (name == names.end())
                continue;
            const auto& [nvme, properties] = said;
            Drive& drive = self.drives_[name->second];
            drive.owner = &self;
            drive.object = object;
            drive.model = models[object];
            // What was learnt the last time stays until the drive's new answer is here.
            if (const auto old = before.find(name->second); old != before.end() && old->second.model == drive.model)
                drive.smart = std::move(old->second.smart);
            smartOf(properties, nvme, drive.smart);
            drive.updated = counted(properties, "SmartUpdated", true).has_value();
            drive.smart.firmware = firmware[object];
            sd_bus_slot* slot = nullptr;
            if (sd_bus_call_method_async(self.bus_.get(), &slot, kService, object.c_str(),
                                         nvme ? "org.freedesktop.UDisks2.NVMe.Controller" : "org.freedesktop.UDisks2.Drive.Ata",
                                         "SmartGetAttributes", nvme ? &DriveHealth::nvmeDetails : &DriveHealth::ataDetails, &drive,
                                         "a{sv}", 0) >= 0)
                drive.details.reset(slot);
        }
        return 0;
    });
}

int DriveHealth::ataDetails(sd_bus_message* reply, void* data, sd_bus_error* error)
{
    auto& drive = *static_cast<Drive*>(data);
    drive.smart.read = drive.updated;  // without the table, the drive object's own word is still worth showing
    if (sd_bus_message_is_method_error(reply, nullptr) > 0)
        return 0;
    return guarded(reply, error, [&] {
        constexpr double kZeroCelsius = 273.15;
        enum : std::int32_t { Milliseconds = 2, Millikelvin = 4 };  // UDisks2's units
        if (sd_bus_message_has_signature(reply, "a(ysqiiixia{sv})") <= 0)
            return 0;
        std::vector<DriveValue> values;
        check(sd_bus_message_enter_container(reply, 'a', "(ysqiiixia{sv})"), "drive table");
        while (check(sd_bus_message_enter_container(reply, 'r', "ysqiiixia{sv}"), "drive line") > 0) {
            std::uint8_t id = 0;
            const char* name = nullptr;
            std::uint16_t flags = 0;
            std::int32_t score = 0, worst = 0, limit = 0, unit = 0;
            std::int64_t number = 0;
            check(sd_bus_message_read(reply, "ysqiiixi", &id, &name, &flags, &score, &worst, &limit, &number, &unit), "drive line");
            check(sd_bus_message_skip(reply, "a{sv}"), "drive line");
            check(sd_bus_message_exit_container(reply), "drive line");
            DriveValue value{id, inWords(name), DriveValue::Unit::Count, static_cast<double>(number), {}, {}};
            if (unit == Milliseconds) {
                value.unit = DriveValue::Unit::Seconds;
                value.number /= 1000.0;
            } else if (unit == Millikelvin) {
                value.unit = DriveValue::Unit::Celsius;
                value.number = value.number / 1000.0 - kZeroCelsius;
            }
            if (score >= 0)
                value.score = score;
            if (limit > 0)
                value.limit = limit;
            values.push_back(std::move(value));
        }
        check(sd_bus_message_exit_container(reply), "drive table");
        drive.smart.values = std::move(values);
        countAtaValues(drive.model, drive.smart);
        return 0;
    });
}

int DriveHealth::nvmeDetails(sd_bus_message* reply, void* data, sd_bus_error* error)
{
    auto& drive = *static_cast<Drive*>(data);
    drive.smart.read = drive.updated;
    if (sd_bus_message_is_method_error(reply, nullptr) > 0)
        return 0;
    return guarded(reply, error, [&] {
        constexpr double kZeroCelsius = 273.15;
        if (sd_bus_message_has_signature(reply, "a{sv}") <= 0)
            return 0;
        const Properties said = readProperties(reply);
        const auto percent = [&](std::string_view name) -> std::optional<double> {
            const auto value = counted(said, name);
            return value ? std::optional(static_cast<double>(*value)) : std::nullopt;
        };
        if (const auto used = percent("percent_used"))
            drive.smart.lifeLeft = std::max(0.0, 100.0 - *used);
        drive.smart.spare = percent("avail_spare");
        drive.smart.mediaErrors = counted(said, "media_errors");
        drive.smart.powerCycles = counted(said, "power_cycles");
        drive.smart.unsafeShutdowns = counted(said, "unsafe_shutdowns");
        drive.smart.writtenBytes = counted(said, "total_data_written", true);
        drive.smart.readBytes = counted(said, "total_data_read", true);
        drive.smart.values.clear();
        for (const auto& [name, said_value] : said) {
            if (!said_value.list.empty() || said_value.number < 0 || name == "temp_sensors")
                continue;
            DriveValue value{0, inWords(name), DriveValue::Unit::Count, said_value.number, {}, {}};
            if (name.starts_with("total_data_")) {
                value.unit = DriveValue::Unit::Bytes;
            } else if (name == "wctemp" || name == "cctemp") {
                value.name = name == "wctemp" ? "Warning temperature" : "Critical temperature";
                value.unit = DriveValue::Unit::Celsius;
                value.number -= kZeroCelsius;
            } else if (name.ends_with("_time")) {
                value.name += " (minutes)";
            }
            drive.smart.values.push_back(std::move(value));
        }
        return 0;
    });
}

}  // namespace argussweep
