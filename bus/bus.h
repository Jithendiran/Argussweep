// Owners for sd-bus and sd-event objects, and the event loop both programs run.
#pragma once
#include "core/process/handle.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <systemd/sd-bus.h>
#include <systemd/sd-event.h>

namespace argussweep {

struct BusDeleter {
    void operator()(sd_bus* bus) const noexcept { sd_bus_flush_close_unref(bus); }
    void operator()(sd_bus_message* message) const noexcept { sd_bus_message_unref(message); }
    void operator()(sd_bus_slot* slot) const noexcept { sd_bus_slot_unref(slot); }
    void operator()(sd_event* event) const noexcept { sd_event_unref(event); }
    void operator()(sd_event_source* source) const noexcept { sd_event_source_disable_unref(source); }
};
using BusPtr = std::unique_ptr<sd_bus, BusDeleter>;
using MessagePtr = std::unique_ptr<sd_bus_message, BusDeleter>;
using SlotPtr = std::unique_ptr<sd_bus_slot, BusDeleter>;
using EventPtr = std::unique_ptr<sd_event, BusDeleter>;
using EventSourcePtr = std::unique_ptr<sd_event_source, BusDeleter>;

// A failed sd-bus call. Thrown while setting up; inside a method call it becomes a D-Bus error reply.
class BusError : public std::runtime_error {
public:
    BusError(const char* what, int code);
    [[nodiscard]] int code() const noexcept { return code_; }

private:
    int code_;
};
int check(int result, const char* what);  // throws BusError when negative

// Runs one method handler. Exceptions must not travel through sd-bus, which is C code.
int guarded(sd_bus_message* call, sd_bus_error* error, const std::function<int()>& handler) noexcept;

// Error names are part of the API: io.github.jithendiran.Argussweep.Monitor1.Error.ProcessGone, ...
int replyError(sd_bus_error* error, ProcessError what);

// Ends the program after `seconds` without use: nothing keeps running when no one is looking.
class IdleTimer {
public:
    IdleTimer(sd_event* event, std::uint64_t seconds);
    void touch() noexcept;                 // used just now
    void hold(bool inUse) noexcept;        // true: never end (someone is subscribed)
    void endSoon() noexcept;               // the last client left: wait only for one that is starting right now

private:
    // The time is over: ends the event loop, and so the program.
    static int fired(sd_event_source* source, std::uint64_t, void* self);
    sd_event* event_;
    std::uint64_t microseconds_;
    EventSourcePtr source_;
};

EventPtr makeEventLoop();                                          // also ends cleanly on SIGTERM and SIGINT
int runEventLoop(sd_event* event, sd_bus* bus, const char* name);  // takes the name on the bus, then runs

}  // namespace argussweep
