#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/collectors/collectors.h"
#include "core/collectors/link.h"
#include "core/collectors/common.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace argussweep {
namespace {

// What a USB device is, from the classes it announces (usb.org "Defined Class Codes"): its own, or those of its
// functions. A device with several functions is what people would call it: a mouse with a keyboard function is a mouse.
std::string usbType(const std::string& devices, const std::string& name, std::string_view product)
{
    const std::string folder = devices + name;
    std::set<std::string> classes{readLine(folder + "/bDeviceClass")};
    bool keyboard = false, mouse = false, bluetooth = false;
    for (const std::string& function : listFolder(folder)) {
        if (!function.starts_with(name + ":"))
            continue;
        const std::string path = folder + "/" + function;
        const std::string kind = readLine(path + "/bInterfaceClass"), protocol = readLine(path + "/bInterfaceProtocol");
        classes.insert(kind);
        keyboard = keyboard || (kind == "03" && protocol == "01");
        mouse = mouse || (kind == "03" && protocol == "02");
        bluetooth = bluetooth || (kind == "e0" && readLine(path + "/bInterfaceSubClass") == "01" && protocol == "01");
    }
    std::string lower(product);
    std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (classes.contains("09"))
        return "hub";
    if (bluetooth)
        return "bluetooth";
    if (classes.contains("0e"))
        return "camera";
    if (classes.contains("01"))
        return "audio";
    if (classes.contains("08"))
        return "usbdrive";
    if (classes.contains("07"))
        return "printer";
    if (mouse && (!keyboard || lower.contains("mouse")))
        return "mouse";
    if (keyboard)
        return "keyboard";
    if (classes.contains("06"))
        return "phone";  // the picture transfer class: phones and cameras
    return "other";
}

// "500mA" as Linux writes it, with a space. Empty for anything else.
std::string mostPower(const std::string& written)
{
    const auto amount = written.ends_with("mA") ? parseNumber<unsigned>(std::string_view(written).substr(0, written.size() - 2)) : std::nullopt;
    return amount ? std::to_string(*amount) + " mA" : std::string();
}

class UsbCollector final : public Collector {
public:
    explicit UsbCollector(const SystemPaths& paths) : sys_(paths.sys) {}
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Usb; }

    [[nodiscard]] std::vector<Device> collect(double) override
    {
        std::vector<Device> out;
        for (const std::string& name : listFolder(sys_ + "/bus/usb/devices")) {
            // "usb1" is a socket controller and "1-2:1.0" is one function of a device.
            if (name.starts_with("usb") || name.contains(':'))
                continue;
            const std::string folder = sys_ + "/bus/usb/devices/" + name;
            std::string product = cleanText(readLine(folder + "/product"), 128), maker = cleanText(readLine(folder + "/manufacturer"), 128);
            if (product.empty())
                product = "USB " + readLine(folder + "/idVendor") + ":" + readLine(folder + "/idProduct");
            const UsbSpeeds speeds = usbSpeeds(folder);
            const auto kind = [](std::optional<double> bits) { return bits ? usbName(*bits) : std::string(); };
            // The device itself always has the driver "usb"; what matters is who controls its first function.
            std::string driver = linkName(folder + "/" + name + ":1.0/driver");
            std::string type = usbType(sys_ + "/bus/usb/devices/", name, product);
            out.push_back({"usb:" + name, "usb", "", std::move(product),
                           {
                               Reading::maybe(MetricId::UsbSpeed, speeds.now),
                               Reading::maybeText(MetricId::UsbSpeedKind, kind(speeds.now)),
                               Reading::maybe(MetricId::UsbSpeedMax, speeds.most),
                               Reading::maybeText(MetricId::UsbSpeedMaxKind, kind(speeds.most)),
                               Reading::maybeText(MetricId::DeviceMaker, std::move(maker)),
                               Reading::maybeText(MetricId::UsbVersion, cleanText(readLine(folder + "/version"), 16)),
                               Reading::maybeText(MetricId::UsbMostPower, mostPower(readLine(folder + "/bMaxPower"))),
                               Reading::maybeText(MetricId::DeviceDriver, std::move(driver)),
                               Reading::text(MetricId::DeviceLocation, name),
                               Reading::text(MetricId::DeviceType, std::move(type)),
                           }});
        }
        return out;
    }

private:
    std::string sys_;
};

}  // namespace

std::unique_ptr<Collector> makeUsbCollector(const SystemPaths& paths) { return std::make_unique<UsbCollector>(paths); }

}  // namespace argussweep
