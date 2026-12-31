// The D-Bus interface io.github.jithendiran.Argussweep.Helper1: a fixed, short list of requests.
// A request names a process by number and start time, or nothing at all. It can never name a file or a command.
#pragma once
#include "bus/client_watch.h"
#include "core/collectors/privileged.h"
#include "core/process/table.h"
#include "helper/authorizer.h"

#include <string>

namespace argussweep {

class HelperService {
public:
    // All arguments must outlive this object.
    HelperService(sd_bus* bus, Authorizer& authorizer, IdleTimer& idle, const SystemPaths& paths);

private:
    using Method = int (HelperService::*)(sd_bus_message*, sd_bus_error*);
    // Asks for permission first; the method runs only after a yes.
    template <Method method, const char* action>
    static int handle(sd_bus_message* call, void* self, sd_bus_error* error) noexcept;
    static const sd_bus_vtable kInterface[];
    // Called with polkit's verdict: runs the method after a yes, else sends the refusal.
    void answer(sd_bus_message* call, Method method, Verdict verdict) noexcept;

    // Sends a list of devices as the answer.
    static int replyDevices(sd_bus_message* call, const std::vector<Device>& devices);
    // Only the permission counts: answers that it was given.
    int unlock(sd_bus_message* call, sd_bus_error* error);
    // The details of any user's process.
    int getProcessDetails(sd_bus_message* call, sd_bus_error* error);
    // A list of any user's process.
    int getProcessList(sd_bus_message* call, sd_bus_error* error);
    // Does one of the few actions to any user's process, and writes it to the journal.
    int control(sd_bus_message* call, sd_bus_error* error);
    // Readings only root may read, such as power. Needs no password.
    int getHardware(sd_bus_message* call, sd_bus_error* error);
    // The largest kinds of Linux' own memory. Needs the password, like the processes.
    int getKernelMemory(sd_bus_message* call, sd_bus_error* error);
    // The process list with what Linux hides about other users' programs.
    int getProcesses(sd_bus_message* call, sd_bus_error* error);
    // The same, and how fast each one fetches data from RAM.
    int getProcessesWithMemoryReads(sd_bus_message* call, sd_bus_error* error);

    Authorizer& authorizer_;
    IdleTimer& idle_;
    std::string proc_;
    ClientWatch clients_;  // the helper ends when the last of them leaves the bus
    PrivilegedHardware hardware_;
    std::vector<Device> kernelCaches_;
    double kernelRead_ = 0;
    ProcessTable processes_;
    double memoryReadsAsked_ = 0;  // when; the counters are let go a while later
    SlotPtr object_;
};

}  // namespace argussweep
