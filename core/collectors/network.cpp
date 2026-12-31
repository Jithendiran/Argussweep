#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/base/rate.h"
#include "core/base/ethernet.h"
#include "core/base/wifi.h"
#include "core/collectors/collectors.h"
#include "core/collectors/common.h"

#include <arpa/inet.h>
#include <array>
#include <ifaddrs.h>
#include <map>
#include <netinet/in.h>
#include <set>

namespace argussweep {
namespace {

struct NetRates {
    CounterRate receive, send;
};

struct AdapterAddresses {
    std::string v4, v6;  // several are joined by ", "
};
using Addresses = std::map<std::string, AdapterAddresses>;

// The addresses of every adapter, by its name.
Addresses readAddresses()
{
    Addresses out;
    ifaddrs* raw = nullptr;
    if (::getifaddrs(&raw) != 0)
        return out;
    const std::unique_ptr<ifaddrs, decltype(&::freeifaddrs)> list(raw, &::freeifaddrs);
    for (const ifaddrs* item = list.get(); item != nullptr; item = item->ifa_next) {
        if (item->ifa_addr == nullptr)
            continue;
        const void* address = nullptr;
        const int family = item->ifa_addr->sa_family;
        if (family == AF_INET)
            address = &reinterpret_cast<const sockaddr_in*>(item->ifa_addr)->sin_addr;
        else if (family == AF_INET6)
            address = &reinterpret_cast<const sockaddr_in6*>(item->ifa_addr)->sin6_addr;
        std::array<char, INET6_ADDRSTRLEN> text{};
        if (address == nullptr || ::inet_ntop(family, address, text.data(), text.size()) == nullptr)
            continue;
        AdapterAddresses& adapter = out[item->ifa_name];
        std::string& known = family == AF_INET ? adapter.v4 : adapter.v6;
        known += (known.empty() ? "" : ", ") + std::string(text.data());
    }
    return out;
}

class NetworkCollector final : public Collector {
public:
    explicit NetworkCollector(const SystemPaths& paths) : sys_(paths.sys) {}
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Network; }

    [[nodiscard]] std::vector<Device> collect(double nowSeconds) override
    {
        std::vector<Device> out;
        const Addresses addresses = readAddresses();
        std::set<std::string> seen;
        for (const std::string& name : listFolder(sys_ + "/class/net")) {
            if (name == "lo")
                continue;
            seen.insert(name);
            out.push_back(readAdapter(name, addresses, nowSeconds));
        }
        forgetMissing(rates_, seen);
        forgetMissing(top_, seen);
        return out;
    }

    void rest() noexcept override { top_.clear(); }

private:
    // The fastest the adapter itself can do, asked once: it does not change while the adapter is there.
    [[nodiscard]] std::optional<double> topRate(const std::string& name, const std::string& folder, bool wireless)
    {
        const auto known = top_.find(name);
        if (known != top_.end())
            return known->second;
        std::optional<double> rate;
        if (!wireless)
            rate = ethernetTopRate(name);
        else if (const auto wiphy = readUnsigned(folder + "/phy80211/index"))
            rate = wifiTopRate(static_cast<unsigned>(*wiphy));
        return top_.emplace(name, rate).first->second;
    }

    [[nodiscard]] Device readAdapter(const std::string& name, const Addresses& addresses, double nowSeconds)
    {
        const std::string folder = sys_ + "/class/net/" + name;
        const auto counter = [&](const char* file) { return readUnsigned(folder + "/statistics/" + file); };
        const auto sum = [&](const char* a, const char* b) -> std::optional<std::uint64_t> {
            const auto first = counter(a), second = counter(b);
            return first && second ? std::optional(*first + *second) : std::nullopt;
        };
        const auto received = counter("rx_bytes"), sent = counter("tx_bytes");
        NetRates& rates = rates_[name];
        const auto receiveRate = received ? rates.receive.update(*received, nowSeconds) : std::nullopt;
        const auto sendRate = sent ? rates.send.update(*sent, nowSeconds) : std::nullopt;

        const bool physical = exists(folder + "/device"), wireless = exists(folder + "/wireless") || exists(folder + "/phy80211");
        const std::string kind = !physical ? "Virtual" : wireless ? "Wi-Fi" : "Ethernet";
        const std::string state = readLine(folder + "/operstate");
        const auto address = addresses.find(name);
        // The driver answers -1 or an error when there is no cable, and has no such file for Wi-Fi: that is asked for.
        const auto megabits = static_cast<double>(readSigned(folder + "/speed").value_or(0));
        WifiRates speeds{megabits > 0 ? std::optional(megabits * 1e6) : std::nullopt, {}};
        speeds.receive = speeds.send;  // a cable is as fast one way as the other
        if (wireless && state == "up")
            if (const auto index = readUnsigned(folder + "/ifindex"))
                speeds = wifiBitRates(static_cast<unsigned>(*index));
        const Status rateStatus = received ? Status::Waiting : Status::Failed;
        const auto written = [&](std::string AdapterAddresses::*part) {
            return address == addresses.end() || (address->second.*part).empty() ? std::string("None") : address->second.*part;
        };
        Device device{"net:" + name, physical ? "net" : "net-virtual", "", kind + " · " + cleanText(name, 64),
                {
                    Reading::maybe(MetricId::NetReceiveRate, receiveRate, rateStatus),
                    Reading::maybe(MetricId::NetSendRate, sendRate, rateStatus),
                    Reading::text(MetricId::NetState, state == "up" ? "Connected" : state == "down" ? "Not connected" : "Unknown"),
                    Reading::maybe(MetricId::NetLinkSpeed, speeds.send),
                    Reading::maybe(MetricId::NetLinkSpeedReceive, speeds.receive),
                    Reading::maybe(MetricId::NetReceiveTotal, received, Status::Failed),
                    Reading::maybe(MetricId::NetSendTotal, sent, Status::Failed),
                    Reading::maybe(MetricId::NetErrors, sum("rx_errors", "tx_errors"), Status::Failed),
                    Reading::maybe(MetricId::NetDropped, sum("rx_dropped", "tx_dropped"), Status::Failed),
                    Reading::text(MetricId::NetAddress, written(&AdapterAddresses::v4)),
                    Reading::text(MetricId::NetAddress6, written(&AdapterAddresses::v6)),
                    Reading::maybeText(MetricId::NetHardwareAddress, cleanText(readLine(folder + "/address"), 64)),
                    Reading::maybe(MetricId::NetTemperature, physical ? hwmonTemperature(sys_, folder + "/device") : std::nullopt),
                    Reading::maybe(MetricId::NetMtu, readUnsigned(folder + "/mtu")),
                    Reading::text(MetricId::DeviceType, !physical ? "virtual" : wireless ? "wifi" : "ethernet"),
                }};
        if (physical) {
            device.readings.push_back(Reading::maybe(MetricId::NetLinkSpeedMax, topRate(name, folder, wireless)));
            appendIdentity(device.readings, folder + "/device");
        }
        return device;
    }

    std::string sys_;
    std::map<std::string, NetRates> rates_;
    std::map<std::string, std::optional<double>> top_;
};

}  // namespace

std::unique_ptr<Collector> makeNetworkCollector(const SystemPaths& paths) { return std::make_unique<NetworkCollector>(paths); }

}  // namespace argussweep
