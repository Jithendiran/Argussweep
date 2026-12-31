// The D-Bus interface io.github.jithendiran.Argussweep.Monitor1. Only translates: reading is done by the library.
// One thread and one event loop: no two pieces of this program ever run at the same time, so there is nothing to lock.
#pragma once
#include "bus/client_watch.h"
#include "core/sampler.h"
#include "service/subscriptions.h"

#include <string>

namespace argussweep {

class MonitorService {
public:
    // All arguments must outlive this object.
    MonitorService(sd_event* event, sd_bus* bus, Sampler& sampler, IdleTimer& idle, std::string proc);

private:
    using Method = int (MonitorService::*)(sd_bus_message*, sd_bus_error*);
    // Called by sd-bus for every method: notes the use, watches the client and runs the method without letting errors out.
    template <Method method>
    static int handle(sd_bus_message* call, void* self, sd_bus_error* error) noexcept;
    static const sd_bus_vtable kInterface[];

    // The version, and the catalogue of all readings.
    int describe(sd_bus_message* call, sd_bus_error* error);
    // A client says how often and what it wants read. Answers with the interval really used.
    int subscribe(sd_bus_message* call, sd_bus_error* error);
    // A client wants nothing any more.
    int unsubscribe(sd_bus_message* call, sd_bus_error* error);
    // The devices of the asked topics from the last sample.
    int getDevices(sd_bus_message* call, sd_bus_error* error);
    // The process list of the last sample.
    int getProcesses(sd_bus_message* call, sd_bus_error* error);
    // Everything known about one process, read now.
    int getProcessDetails(sd_bus_message* call, sd_bus_error* error);
    // One long list of a process, read now.
    int getProcessList(sd_bus_message* call, sd_bus_error* error);
    // Does one of the few actions to a process, with the rights of the user.
    int control(sd_bus_message* call, sd_bus_error* error);
    // How much the service itself uses: memory, clients, and the time for each topic.
    int getDiagnostics(sd_bus_message* call, sd_bus_error* error);

    // Forgets the wish of a client.
    void removeClient(const std::string& client);
    // A client is gone from the bus. Without any other the service ends soon.
    void clientLeft(const std::string& client);
    // Starts, changes or stops the reading, after a wish has changed.
    void subscriptionsChanged();
    // Sets the moment of the next sample.
    void startTimer(std::uint64_t delayMicroseconds);
    // Reads what all clients want together, and tells them that there is something new.
    void sampleNow();
    // It is time for a sample. The next one is counted from its end, so a slow computer never gets a queue of them.
    static int onTimer(sd_event_source*, std::uint64_t scheduled, void* self);

    sd_event* event_;
    sd_bus* bus_;
    Sampler& sampler_;
    IdleTimer& idle_;
    std::string proc_;
    Subscriptions subscriptions_;
    double lastSampleSeconds_ = 0;
    ClientWatch clients_;  // everyone who ever asked something and is still on the bus
    EventSourcePtr timer_;
    SlotPtr object_;
};

}  // namespace argussweep
