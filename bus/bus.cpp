#include "bus/bus.h"

#include "bus/log.h"
#include "product.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <string>

namespace argussweep {
namespace {

constexpr std::uint64_t kMicrosecondsPerSecond = 1'000'000;

struct ErrorName {
    const char* suffix;
    const char* text;
};

// The public name and text of an error, as clients get it.
ErrorName errorName(ProcessError what)
{
    switch (what) {
    case ProcessError::Gone: return {"ProcessGone", "The process has ended."};
    case ProcessError::NeedsAdmin: return {"NeedsAdmin", "Linux allows this only with administrator access."};
    case ProcessError::Refused: return {"Refused", "This process cannot be changed from here."};
    case ProcessError::InvalidArgument: return {"InvalidArgument", "The request is not valid."};
    case ProcessError::Failed: break;
    }
    return {"Failed", "The request did not work."};
}

}  // namespace

BusError::BusError(const char* what, int code) : std::runtime_error(std::string(what) + ": " + std::strerror(code)), code_(code) {}

int check(int result, const char* what)
{
    if (result < 0)
        throw BusError(what, -result);
    return result;
}

int guarded(sd_bus_message* call, sd_bus_error* error, const std::function<int()>& handler) noexcept
{
    const char* const member = sd_bus_message_get_member(call);
    try {
        return handler();
    } catch (const BusError& failure) {
        log::error("{}: {}", member != nullptr ? member : "?", failure.what());
        return sd_bus_error_set_errno(error, failure.code());
    } catch (const std::exception& failure) {
        log::error("{}: {}", member != nullptr ? member : "?", failure.what());
        return sd_bus_error_set_errno(error, EIO);
    }
}

int replyError(sd_bus_error* error, ProcessError what)
{
    const ErrorName name = errorName(what);
    return sd_bus_error_set(error, (std::string(product::kServiceName) + ".Error." + name.suffix).c_str(), name.text);
}

IdleTimer::IdleTimer(sd_event* event, std::uint64_t seconds) : event_(event), microseconds_(seconds * kMicrosecondsPerSecond)
{
    sd_event_source* source = nullptr;
    check(sd_event_add_time_relative(event, &source, CLOCK_MONOTONIC, microseconds_, 0, &IdleTimer::fired, this), "idle timer");
    source_.reset(source);
}

void IdleTimer::touch() noexcept { (void)sd_event_source_set_time_relative(source_.get(), microseconds_); }

void IdleTimer::hold(bool inUse) noexcept
{
    touch();
    (void)sd_event_source_set_enabled(source_.get(), inUse ? SD_EVENT_OFF : SD_EVENT_ONESHOT);
}

void IdleTimer::endSoon() noexcept
{
    constexpr std::uint64_t kSoonSeconds = 2;
    (void)sd_event_source_set_time_relative(source_.get(), std::min(microseconds_, kSoonSeconds * kMicrosecondsPerSecond));
    (void)sd_event_source_set_enabled(source_.get(), SD_EVENT_ONESHOT);
}

int IdleTimer::fired(sd_event_source*, std::uint64_t, void* self)
{
    log::debug("not used any more, stopping");
    return sd_event_exit(static_cast<IdleTimer*>(self)->event_, 0);
}

EventPtr makeEventLoop()
{
    sd_event* raw = nullptr;
    check(sd_event_new(&raw), "event loop");
    EventPtr event(raw);
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGTERM);
    sigaddset(&signals, SIGINT);
    if (sigprocmask(SIG_BLOCK, &signals, nullptr) != 0)
        throw BusError("block signals", errno);
    // Without a handler, sd-event ends the loop when the signal comes.
    check(sd_event_add_signal(raw, nullptr, SIGTERM, nullptr, nullptr), "SIGTERM");
    check(sd_event_add_signal(raw, nullptr, SIGINT, nullptr, nullptr), "SIGINT");
    return event;
}

int runEventLoop(sd_event* event, sd_bus* bus, const char* name)
{
    check(sd_bus_attach_event(bus, event, SD_EVENT_PRIORITY_NORMAL), "attach the bus");
    check(sd_bus_set_exit_on_disconnect(bus, 1), "end when the bus ends");
    // Last, when everything is ready to answer.
    check(sd_bus_request_name(bus, name, 0), "take the bus name");
    log::debug("ready as {}", name);
    return check(sd_event_loop(event), "event loop");
}

}  // namespace argussweep
