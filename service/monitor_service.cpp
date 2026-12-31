#include "service/monitor_service.h"

#include "bus/log.h"
#include "bus/wire.h"
#include "core/base/file.h"
#include "core/base/parse.h"
#include "core/process/control.h"
#include "core/process/details.h"
#include "product.h"

namespace argussweep {
namespace {

constexpr std::uint64_t kMicrosecondsPerMs = 1000;
constexpr std::uint64_t kTimerSlack = 20 * kMicrosecondsPerMs;  // lets the processor wake once for several timers

// Reads the list of topic names of a call. An unknown name is an error for the client.
TopicSet readTopics(sd_bus_message* call, sd_bus_error* error)
{
    TopicSet topics;
    check(sd_bus_message_enter_container(call, SD_BUS_TYPE_ARRAY, "s"), "topics");
    const char* name = nullptr;
    while (check(sd_bus_message_read(call, "s", &name), "topic") > 0) {
        const auto topic = topicFromName(name);
        if (!topic) {
            replyError(error, ProcessError::InvalidArgument);
            return {};
        }
        topics.add(*topic);
    }
    check(sd_bus_message_exit_container(call), "topics");
    return topics;
}

// The memory this service holds, in bytes.
std::uint64_t ownMemory()
{
    const ReadResult status = readFile("/proc/self/status");
    const auto field = status ? findField(*status, "VmRSS") : std::nullopt;
    return field ? parseBytes(*field).value_or(0) : 0;
}

}  // namespace

template <MonitorService::Method method>
int MonitorService::handle(sd_bus_message* call, void* data, sd_bus_error* error) noexcept
{
    auto* const self = static_cast<MonitorService*>(data);
    if (self->subscriptions_.empty())
        self->idle_.touch();
    return guarded(call, error, [&] {
        // Gone already: no one would get the answer, and a subscription of theirs would never end.
        if (!self->clients_.add(call))
            return 1;
        return (self->*method)(call, error);
    });
}

const sd_bus_vtable MonitorService::kInterface[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD_WITH_ARGS("Describe", SD_BUS_NO_ARGS, SD_BUS_RESULT("u", version, "a(sssssss)", metrics),
                            &MonitorService::handle<&MonitorService::describe>, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("Subscribe", SD_BUS_ARGS("u", interval_ms, "as", topics), SD_BUS_RESULT("u", interval_ms),
                            &MonitorService::handle<&MonitorService::subscribe>, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("Unsubscribe", SD_BUS_NO_ARGS, SD_BUS_NO_RESULT,
                            &MonitorService::handle<&MonitorService::unsubscribe>, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("GetDevices", SD_BUS_ARGS("as", topics), SD_BUS_RESULT("t", sequence, "a" ARGUSSWEEP_DEVICE, devices),
                            &MonitorService::handle<&MonitorService::getDevices>, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("GetProcesses", SD_BUS_NO_ARGS, SD_BUS_RESULT("t", sequence, "a" ARGUSSWEEP_PROCESS, processes),
                            &MonitorService::handle<&MonitorService::getProcesses>, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("GetProcessDetails", SD_BUS_ARGS("u", pid, "t", start), SD_BUS_RESULT("a" ARGUSSWEEP_READING, readings),
                            &MonitorService::handle<&MonitorService::getProcessDetails>, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("GetProcessList", SD_BUS_ARGS("u", pid, "t", start, "s", list),
                            SD_BUS_RESULT("as", columns, "aas", rows, "b", cut),
                            &MonitorService::handle<&MonitorService::getProcessList>, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("ControlProcess", SD_BUS_ARGS("u", pid, "t", start, "s", action, "s", argument), SD_BUS_NO_RESULT,
                            &MonitorService::handle<&MonitorService::control>, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("GetDiagnostics", SD_BUS_NO_ARGS,
                            SD_BUS_RESULT("t", memory_bytes, "u", clients, "u", interval_ms, "a(stdd)", topics),
                            &MonitorService::handle<&MonitorService::getDiagnostics>, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_SIGNAL_WITH_ARGS("Sampled", SD_BUS_ARGS("t", sequence), 0),
    SD_BUS_VTABLE_END};

MonitorService::MonitorService(sd_event* event, sd_bus* bus, Sampler& sampler, IdleTimer& idle, std::string proc)
    : event_(event), bus_(bus), sampler_(sampler), idle_(idle), proc_(std::move(proc)),
      clients_(bus, [this](const std::string& client) { clientLeft(client); })
{
    sd_bus_slot* slot = nullptr;
    check(sd_bus_add_object_vtable(bus, &slot, product::kServicePath, product::kServiceName, kInterface, this), "publish the interface");
    object_.reset(slot);
}

int MonitorService::describe(sd_bus_message* call, sd_bus_error*)
{
    const MessagePtr reply = wire::replyTo(call);
    check(sd_bus_message_append(reply.get(), "u", wire::kApiVersion), "version");
    wire::appendCatalogue(reply.get());
    return wire::send(reply);
}

int MonitorService::subscribe(sd_bus_message* call, sd_bus_error* error)
{
    std::uint32_t interval = 0;
    check(sd_bus_message_read(call, "u", &interval), "interval");
    const TopicSet topics = readTopics(call, error);
    if (sd_bus_error_is_set(error))
        return -EINVAL;
    const std::string client = sd_bus_message_get_sender(call);
    interval = subscriptions_.set(client, interval, topics);
    log::debug("{} subscribed every {} ms", client, interval);
    subscriptionsChanged();
    return sd_bus_reply_method_return(call, "u", interval);
}

int MonitorService::unsubscribe(sd_bus_message* call, sd_bus_error*)
{
    removeClient(sd_bus_message_get_sender(call));
    return sd_bus_reply_method_return(call, nullptr);
}

int MonitorService::getDevices(sd_bus_message* call, sd_bus_error* error)
{
    const TopicSet topics = readTopics(call, error);
    if (sd_bus_error_is_set(error))
        return -EINVAL;
    const MessagePtr reply = wire::replyTo(call);
    check(sd_bus_message_append(reply.get(), "t", sampler_.sequence()), "sequence");
    check(sd_bus_message_open_container(reply.get(), SD_BUS_TYPE_ARRAY, ARGUSSWEEP_DEVICE), "devices");
    for (std::size_t i = 0; i < kTopicCount; ++i)
        if (const auto topic = static_cast<Topic>(i); topics.has(topic))
            wire::append(reply.get(), std::span<const Device>(sampler_.devices(topic)));
    check(sd_bus_message_close_container(reply.get()), "devices");
    return wire::send(reply);
}

int MonitorService::getProcesses(sd_bus_message* call, sd_bus_error*)
{
    const MessagePtr reply = wire::replyTo(call);
    check(sd_bus_message_append(reply.get(), "t", sampler_.sequence()), "sequence");
    wire::append(reply.get(), std::span<const ProcessSample>(sampler_.processes()));
    return wire::send(reply);
}

int MonitorService::getProcessDetails(sd_bus_message* call, sd_bus_error* error)
{
    const auto process = ProcessHandle::open(proc_, wire::readKey(call));
    if (!process)
        return replyError(error, process.error());
    const MessagePtr reply = wire::replyTo(call);
    wire::append(reply.get(), std::span<const Reading>(readProcessDetails(proc_, *process)));
    return wire::send(reply);
}

int MonitorService::getProcessList(sd_bus_message* call, sd_bus_error* error)
{
    const ProcessKey key = wire::readKey(call);
    const char* name = nullptr;
    check(sd_bus_message_read(call, "s", &name), "list");
    const auto list = processListFromName(name);
    if (!list)
        return replyError(error, ProcessError::InvalidArgument);
    const auto process = ProcessHandle::open(proc_, key);
    if (!process)
        return replyError(error, process.error());
    const auto table = readProcessList(*process, *list);
    if (!table)
        return replyError(error, table.error());
    const MessagePtr reply = wire::replyTo(call);
    wire::append(reply.get(), *table);
    return wire::send(reply);
}

int MonitorService::control(sd_bus_message* call, sd_bus_error* error)
{
    const ProcessKey key = wire::readKey(call);
    const char *name = nullptr, *argument = nullptr;
    check(sd_bus_message_read(call, "ss", &name, &argument), "action");
    const auto action = processActionFromName(name);
    if (!action)
        return replyError(error, ProcessError::InvalidArgument);
    if (const auto result = controlProcess(proc_, key, *action, argument); !result)
        return replyError(error, result.error());
    log::info("{} for process {}", name, key.pid);
    return sd_bus_reply_method_return(call, nullptr);
}

int MonitorService::getDiagnostics(sd_bus_message* call, sd_bus_error*)
{
    const MessagePtr reply = wire::replyTo(call);
    check(sd_bus_message_append(reply.get(), "tuu", ownMemory(), static_cast<std::uint32_t>(subscriptions_.size()),
                                subscriptions_.empty() ? 0U : subscriptions_.intervalMs()),
          "totals");
    check(sd_bus_message_open_container(reply.get(), SD_BUS_TYPE_ARRAY, "(stdd)"), "timings");
    for (std::size_t i = 0; i < kTopicCount; ++i) {
        const auto topic = static_cast<Topic>(i);
        const TopicTiming& timing = sampler_.timing(topic);
        check(sd_bus_message_append(reply.get(), "(stdd)", topicName(topic).data(), timing.samples, timing.lastMs, timing.longestMs), "timing");
    }
    check(sd_bus_message_close_container(reply.get()), "timings");
    return wire::send(reply);
}

void MonitorService::removeClient(const std::string& client)
{
    subscriptions_.remove(client);
    subscriptionsChanged();
    log::debug("{} is not subscribed any more", client);
}

// Its window was closed, or it crashed. Nothing of this program may stay behind when the last one is gone.
void MonitorService::clientLeft(const std::string& client)
{
    removeClient(client);
    if (clients_.empty())
        idle_.endSoon();
}

void MonitorService::subscriptionsChanged()
{
    idle_.hold(!subscriptions_.empty());
    if (subscriptions_.empty()) {
        timer_.reset();
        sampler_.sample({});  // puts every reader to rest
        return;
    }
    // Soon, not now: a page that changes its wish twice in a row causes one reading. And never right after the last
    // one: a speed or share worked out over a few milliseconds is far off (one clock tick can look like 10%).
    const double wait = lastSampleSeconds_ + kMinIntervalMs / 1000.0 - steadySeconds();
    startTimer(std::max(kMicrosecondsPerMs, static_cast<std::uint64_t>(std::max(0.0, wait) * 1e6)));
}

void MonitorService::startTimer(std::uint64_t delayMicroseconds)
{
    sd_event_source* source = nullptr;
    check(sd_event_add_time_relative(event_, &source, CLOCK_MONOTONIC, delayMicroseconds, kTimerSlack, &MonitorService::onTimer, this), "timer");
    timer_.reset(source);
}

int MonitorService::onTimer(sd_event_source* source, std::uint64_t, void* data)
{
    auto& self = *static_cast<MonitorService*>(data);
    try {
        self.sampleNow();
    } catch (const std::exception& failure) {
        log::error("reading: {}", failure.what());  // try again next time
    }
    // From the end of this reading: a slow computer gets fewer readings, never a queue of them.
    if (const int result = sd_event_source_set_time_relative(source, self.subscriptions_.intervalMs() * kMicrosecondsPerMs); result < 0)
        return result;
    return sd_event_source_set_enabled(source, SD_EVENT_ONESHOT);
}

void MonitorService::sampleNow()
{
    sampler_.sample(subscriptions_.topics());
    lastSampleSeconds_ = steadySeconds();
    // A small message to the subscribers only; each fetches just what it shows, when it is ready for it.
    subscriptions_.forEachClient([this](const std::string& client) {
        sd_bus_message* raw = nullptr;
        check(sd_bus_message_new_signal(bus_, &raw, product::kServicePath, product::kServiceName, "Sampled"), "signal");
        const MessagePtr signal(raw);
        check(sd_bus_message_append(raw, "t", sampler_.sequence()), "signal");
        check(sd_bus_send_to(bus_, raw, client.c_str(), nullptr), "signal");
    });
}

}  // namespace argussweep
