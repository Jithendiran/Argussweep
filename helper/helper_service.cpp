#include "helper/helper_service.h"

#include "bus/log.h"
#include "bus/wire.h"
#include "core/base/file.h"
#include "core/process/control.h"
#include "core/process/details.h"
#include "core/sampler.h"
#include "product.h"

#include <cerrno>
#include <thread>
#include <unistd.h>

namespace argussweep {
namespace {

constexpr double kForgetCountersSeconds = 10;

// The public name of an error of the helper.
std::string errorName(const char* suffix) { return std::string(product::kHelperName) + ".Error." + suffix; }

}  // namespace

template <HelperService::Method method, const char* action>
int HelperService::handle(sd_bus_message* call, void* data, sd_bus_error* error) noexcept
{
    auto* const self = static_cast<HelperService*>(data);
    self->idle_.touch();
    return guarded(call, error, [&] {
        if (!self->clients_.add(call))
            return 1;  // gone already: nobody to ask for a password
        // shared_ptr only because std::function must be able to copy what it holds.
        const std::shared_ptr<sd_bus_message> kept(sd_bus_message_ref(call), BusDeleter{});
        self->authorizer_.ask(call, action, [self, kept](Verdict verdict) { self->answer(kept.get(), method, verdict); });
        return 1;  // the reply follows
    });
}

void HelperService::answer(sd_bus_message* call, Method method, Verdict verdict) noexcept
{
    idle_.touch();
    sd_bus_error error = SD_BUS_ERROR_NULL;
    int result = 0;
    switch (verdict) {
    case Verdict::Allowed: result = guarded(call, &error, [&] { return (this->*method)(call, &error); }); break;
    case Verdict::Denied: result = sd_bus_error_set(&error, errorName("NeedsAdmin").c_str(), "Administrator access was not given."); break;
    case Verdict::Cancelled: result = sd_bus_error_set(&error, errorName("Cancelled").c_str(), "The password window was closed."); break;
    case Verdict::Failed: result = sd_bus_error_set(&error, errorName("Failed").c_str(), "Permission could not be checked."); break;
    }
    if (sd_bus_error_is_set(&error))
        (void)sd_bus_reply_method_error(call, &error);
    else if (result < 0)
        (void)sd_bus_reply_method_errno(call, result, nullptr);
    sd_bus_error_free(&error);
}

const sd_bus_vtable HelperService::kInterface[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD_WITH_ARGS("Unlock", SD_BUS_NO_ARGS, SD_BUS_NO_RESULT,
                            (&HelperService::handle<&HelperService::unlock, product::kActionRead>), SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("GetProcessDetails", SD_BUS_ARGS("u", pid, "t", start), SD_BUS_RESULT("a" ARGUSSWEEP_READING, readings),
                            (&HelperService::handle<&HelperService::getProcessDetails, product::kActionRead>), SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("GetProcessList", SD_BUS_ARGS("u", pid, "t", start, "s", list),
                            SD_BUS_RESULT("as", columns, "aas", rows, "b", cut),
                            (&HelperService::handle<&HelperService::getProcessList, product::kActionRead>), SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("GetHardware", SD_BUS_NO_ARGS, SD_BUS_RESULT("a" ARGUSSWEEP_DEVICE, devices),
                            (&HelperService::handle<&HelperService::getHardware, product::kActionHardware>), SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("GetKernelMemory", SD_BUS_NO_ARGS, SD_BUS_RESULT("a" ARGUSSWEEP_DEVICE, devices),
                            (&HelperService::handle<&HelperService::getKernelMemory, product::kActionRead>), SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("GetProcesses", SD_BUS_NO_ARGS, SD_BUS_RESULT("a" ARGUSSWEEP_PROCESS, processes),
                            (&HelperService::handle<&HelperService::getProcesses, product::kActionRead>), SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("GetProcessesWithMemoryReads", SD_BUS_NO_ARGS, SD_BUS_RESULT("a" ARGUSSWEEP_PROCESS, processes),
                            (&HelperService::handle<&HelperService::getProcessesWithMemoryReads, product::kActionRead>), SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD_WITH_ARGS("ControlProcess", SD_BUS_ARGS("u", pid, "t", start, "s", action, "s", argument), SD_BUS_NO_RESULT,
                            (&HelperService::handle<&HelperService::control, product::kActionControl>), SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END};

HelperService::HelperService(sd_bus* bus, Authorizer& authorizer, IdleTimer& idle, const SystemPaths& paths)
    : authorizer_(authorizer), idle_(idle), proc_(paths.proc),
      clients_(bus, [this](const std::string&) {
          if (clients_.empty())
              idle_.endSoon();
      }),
      hardware_(paths),
      processes_(paths, std::thread::hardware_concurrency())
{
    sd_bus_slot* slot = nullptr;
    check(sd_bus_add_object_vtable(bus, &slot, product::kHelperPath, product::kHelperName, kInterface, this), "publish the interface");
    object_.reset(slot);
}

int HelperService::unlock(sd_bus_message* call, sd_bus_error*) { return sd_bus_reply_method_return(call, nullptr); }

int HelperService::getProcessDetails(sd_bus_message* call, sd_bus_error* error)
{
    const auto process = ProcessHandle::open(proc_, wire::readKey(call));
    if (!process)
        return replyError(error, process.error());
    const MessagePtr reply = wire::replyTo(call);
    wire::append(reply.get(), std::span<const Reading>(readProcessDetails(proc_, *process)));
    return wire::send(reply);
}

int HelperService::getProcessList(sd_bus_message* call, sd_bus_error* error)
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

int HelperService::control(sd_bus_message* call, sd_bus_error* error)
{
    const ProcessKey key = wire::readKey(call);
    const char *name = nullptr, *argument = nullptr;
    check(sd_bus_message_read(call, "ss", &name, &argument), "action");
    const auto action = processActionFromName(name);
    if (!action)
        return replyError(error, ProcessError::InvalidArgument);
    const auto result = controlProcess(proc_, key, *action, argument);
    // In the journal either way: this changes something as administrator.
    log::info("{} for process {} asked by {}: {}", name, key.pid, sd_bus_message_get_sender(call), result ? "done" : "not done");
    return result ? sd_bus_reply_method_return(call, nullptr) : replyError(error, result.error());
}

int HelperService::getHardware(sd_bus_message* call, sd_bus_error*)
{
    // The app asks this as long as it runs. Its table of programs was closed or locked: the counters are let go.
    const double now = steadySeconds();
    if (now - memoryReadsAsked_ > kForgetCountersSeconds)
        processes_.countMemoryReads(false);
    return replyDevices(call, hardware_.read(now));
}

int HelperService::getKernelMemory(sd_bus_message* call, sd_bus_error* error)
{
    // Asked often while unlocked: repeat the last answer rather than read the kernel again at every question.
    constexpr double kShortestSeconds = 2.0;
    if (const double now = steadySeconds(); kernelCaches_.empty() || now - kernelRead_ >= kShortestSeconds) {
        const ReadResult text = readFile(proc_ + "/slabinfo", kLargeFileLimit);
        if (!text)
            return replyError(error, ProcessError::Failed);
        kernelCaches_ = largestKernelCaches(*text, static_cast<double>(::sysconf(_SC_PAGESIZE)));
        kernelRead_ = now;
    }
    return replyDevices(call, kernelCaches_);
}

// The same list as the user's service has, with what Linux hides from users.
int HelperService::getProcesses(sd_bus_message* call, sd_bus_error*)
{
    const MessagePtr reply = wire::replyTo(call);
    wire::append(reply.get(), std::span<const ProcessSample>(processes_.scan(steadySeconds())));
    return wire::send(reply);
}

int HelperService::getProcessesWithMemoryReads(sd_bus_message* call, sd_bus_error* error)
{
    memoryReadsAsked_ = steadySeconds();
    processes_.countMemoryReads(true);
    return getProcesses(call, error);
}

int HelperService::replyDevices(sd_bus_message* call, const std::vector<Device>& devices)
{
    const MessagePtr reply = wire::replyTo(call);
    check(sd_bus_message_open_container(reply.get(), SD_BUS_TYPE_ARRAY, ARGUSSWEEP_DEVICE), "devices");
    wire::append(reply.get(), std::span<const Device>(devices));
    check(sd_bus_message_close_container(reply.get()), "devices");
    return wire::send(reply);
}

}  // namespace argussweep
