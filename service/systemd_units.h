// The services systemd runs, for the computer and for the signed-in user. Read only: starting and stopping is done by
// the app itself, so that systemd asks the right person for permission.
#pragma once
#include "bus/bus.h"
#include "core/collector.h"

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <string>

namespace argussweep {

class SystemdUnits final : public Collector {
public:
    // `userBus` must outlive this object.
    SystemdUnits(sd_event* event, sd_bus* userBus, const SystemPaths& paths);
    [[nodiscard]] Topic topic() const noexcept override { return Topic::Services; }
    // Answers with the last list received and asks for a new one in the background.
    [[nodiscard]] std::vector<Device> collect(double nowSeconds) override;
    void rest() noexcept override;

private:
    struct Manager {
        const char* scope;  // "system" or "user"
        sd_bus* bus;
        std::vector<std::string> folders;  // where the control groups of its services are
        SlotPtr pending;
        std::vector<Device> services;
        SlotPtr pendingFiles;
        std::map<std::string, std::string, std::less<>> startup;  // unit file -> "enabled", "static" ...
        Status status = Status::Waiting;
    };
    // Asks a systemd for its services, and now and then for how they are started.
    void request(Manager& manager);
    // The list of services: keeps it for the next collect().
    static int received(sd_bus_message* reply, void* manager, sd_bus_error*);
    // How each service is started: "enabled", "disabled", "static" ...
    static int receivedFiles(sd_bus_message* reply, void* manager, sd_bus_error*);

    sd_event* event_;
    BusPtr systemBus_;
    std::array<Manager, 2> managers_;
    double lastRequest_ = 0;
};

}  // namespace argussweep
