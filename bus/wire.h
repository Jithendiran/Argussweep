// How the library's types look on D-Bus. docs/API.md describes the same for client programs.
#pragma once
#include "bus/bus.h"
#include "core/collector.h"
#include "core/process/lists.h"
#include "core/process/table.h"

#include <span>

namespace argussweep::wire {

inline constexpr std::uint32_t kApiVersion = 1;

// A reading: id, status, value (a number or a text).
#define ARGUSSWEEP_READING "(syv)"
// A device: id, kind, parent, name, readings.
#define ARGUSSWEEP_DEVICE "(ssssa" ARGUSSWEEP_READING ")"
// A process: pid, start, parent, user, name, app, state, threads, nice, cpu %, memory, read/s, write/s, gpu %, flags,
// swap, read, written, graphics memory, connections, received/s, sent/s.
#define ARGUSSWEEP_DEVICE_USE "(sddu)"
#define ARGUSSWEEP_PROCESS_FIELDS "utuusssuidtdddu" "ttttudd" "a" ARGUSSWEEP_DEVICE_USE
#define ARGUSSWEEP_PROCESS "(" ARGUSSWEEP_PROCESS_FIELDS ")"
// A list: columns, rows, whether it was cut off.
#define ARGUSSWEEP_TABLE "asaasb"

// Adds readings, as an array.
void append(sd_bus_message* message, std::span<const Reading> readings);
void append(sd_bus_message* message, std::span<const Device> devices);  // only the devices, inside an open array
// Adds the process list, as an array.
void append(sd_bus_message* message, std::span<const ProcessSample> processes);
// Adds a list of a process: columns, rows, whether it was cut.
void append(sd_bus_message* message, const TextTable& table);
void appendCatalogue(sd_bus_message* message);  // a(sssssss): id, label, unit, access, section, source, explanation

// An empty answer to a call.
[[nodiscard]] MessagePtr replyTo(sd_bus_message* call);
// Sends an answer. Returns what a method handler must return.
int send(const MessagePtr& reply);

// Reads "ut": which process a request is about.
[[nodiscard]] ProcessKey readKey(sd_bus_message* call);

}  // namespace argussweep::wire
