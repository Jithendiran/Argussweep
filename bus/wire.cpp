#include "bus/wire.h"

#include "core/metrics.h"

namespace argussweep::wire {
namespace {

// Opens and closes one container, so that they always match.
class Container {
public:
    Container(sd_bus_message* message, char type, const char* contents) : message_(message)
    {
        check(sd_bus_message_open_container(message, type, contents), "open container");
    }
    void close() { check(sd_bus_message_close_container(message_), "close container"); }

private:
    sd_bus_message* message_;
};

// The catalogue's texts come from literals, so they end with a zero byte.
const char* literal(std::string_view text) { return text.data(); }

}  // namespace

void append(sd_bus_message* message, std::span<const Reading> readings)
{
    Container array(message, SD_BUS_TYPE_ARRAY, ARGUSSWEEP_READING);
    for (const Reading& reading : readings) {
        const char* const id = literal(metricInfo(reading.metric).id);
        const auto status = static_cast<unsigned>(reading.status);
        if (const auto* text = std::get_if<std::string>(&reading.value))
            check(sd_bus_message_append(message, ARGUSSWEEP_READING, id, status, "s", text->c_str()), "reading");
        else
            check(sd_bus_message_append(message, ARGUSSWEEP_READING, id, status, "d", std::get<double>(reading.value)), "reading");
    }
    array.close();
}

void append(sd_bus_message* message, std::span<const Device> devices)
{
    for (const Device& device : devices) {
        Container item(message, SD_BUS_TYPE_STRUCT, "ssssa" ARGUSSWEEP_READING);
        check(sd_bus_message_append(message, "ssss", device.id.c_str(), device.kind.c_str(), device.parent.c_str(), device.name.c_str()),
              "device");
        append(message, std::span<const Reading>(device.readings));
        item.close();
    }
}

void append(sd_bus_message* message, std::span<const ProcessSample> processes)
{
    Container array(message, SD_BUS_TYPE_ARRAY, ARGUSSWEEP_PROCESS);
    for (const ProcessSample& p : processes) {
        const char state[] = {p.state, '\0'};
        Container item(message, SD_BUS_TYPE_STRUCT, ARGUSSWEEP_PROCESS_FIELDS);
        check(sd_bus_message_append(message, "utuusssuidtdddu" "ttttudd", static_cast<std::uint32_t>(p.key.pid), p.key.startTicks,
                                    static_cast<std::uint32_t>(p.parent), p.user, p.name.c_str(), p.app.c_str(), state, p.threads, p.nice,
                                    p.cpuPercent, p.memoryBytes, p.readRate, p.writeRate, p.gpuPercent, p.flags,
                                    p.swapBytes, p.readBytes, p.writtenBytes, p.gpuMemoryBytes, p.connections, p.receiveRate, p.sendRate),
              "process");
        Container uses(message, SD_BUS_TYPE_ARRAY, ARGUSSWEEP_DEVICE_USE);
        for (const DeviceUse& use : p.uses)
            check(sd_bus_message_append(message, ARGUSSWEEP_DEVICE_USE, use.device.c_str(), use.first, use.second, use.count), "device use");
        uses.close();
        item.close();
    }
    array.close();
}

void append(sd_bus_message* message, const TextTable& table)
{
    const auto appendRow = [&](const std::vector<std::string>& cells) {
        Container row(message, SD_BUS_TYPE_ARRAY, "s");
        for (const std::string& cell : cells)
            check(sd_bus_message_append(message, "s", cell.c_str()), "cell");
        row.close();
    };
    appendRow(table.columns);
    Container rows(message, SD_BUS_TYPE_ARRAY, "as");
    for (const auto& row : table.rows)
        appendRow(row);
    rows.close();
    check(sd_bus_message_append(message, "b", table.cut ? 1 : 0), "cut");
}

void appendCatalogue(sd_bus_message* message)
{
    Container array(message, SD_BUS_TYPE_ARRAY, "(sssssss)");
    for (const MetricInfo& info : metricCatalogue())
        check(sd_bus_message_append(message, "(sssssss)", literal(info.id), literal(info.label), literal(unitName(info.unit)),
                                    literal(accessName(info.access)), literal(sectionName(info.section)), literal(info.source), literal(info.help)),
              "catalogue");
    array.close();
}

MessagePtr replyTo(sd_bus_message* call)
{
    sd_bus_message* raw = nullptr;
    check(sd_bus_message_new_method_return(call, &raw), "reply");
    return MessagePtr(raw);
}

int send(const MessagePtr& reply) { return check(sd_bus_message_send(reply.get()), "send reply"); }

ProcessKey readKey(sd_bus_message* call)
{
    std::uint32_t pid = 0;
    std::uint64_t start = 0;
    check(sd_bus_message_read(call, "ut", &pid, &start), "read process");
    // A number above the kernel's limit is not a process; 0 is refused by ProcessHandle::open.
    constexpr std::uint32_t kPidLimit = 1U << 22;
    return {pid <= kPidLimit ? static_cast<pid_t>(pid) : 0, start};
}

}  // namespace argussweep::wire
