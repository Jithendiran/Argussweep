// Asks BlueZ for the Bluetooth adapters and the devices they know. What the answer means is decided in service/bluez.cpp.
#pragma once
#include "bus/bus.h"
#include "core/collector.h"
#include "service/bluez.h"

namespace argussweep {

class BluetoothDevices final : public Collector {
public:
    // `event` must outlive this object.
    explicit BluetoothDevices(sd_event* event) : event_(event) {}
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Bluetooth; }
    // Answers with the last list received and asks for a new one in the background.
    [[nodiscard]] std::vector<Device> collect(double nowSeconds) override;
    void rest() noexcept override;

private:
    bool connect();
    // Asks BlueZ for everything it knows. The answer goes to received().
    void request();
    // BlueZ has answered, or there is no BlueZ: keeps the list for the next collect().
    static int received(sd_bus_message* reply, void* self, sd_bus_error* error);

    sd_event* event_;
    BusPtr bus_;
    SlotPtr pending_;
    std::vector<Device> devices_;
    std::map<std::string, BluetoothTraffic> traffic_;  // by the id of the adapter
    double nextRequest_ = 0;
    bool answered_ = false;  // since the last rest()
};

}  // namespace argussweep
