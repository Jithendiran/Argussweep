#include "cli/pages.h"

using namespace Qt::StringLiterals;

namespace argussweep::cli {

const QList<PageDef> &pageDefs()
{
    static const QList<PageDef> pages{
        {.id = u"overview"_s, .title = u"Overview"_s, .subtitle = u"Current use and the apps behind it."_s, .topics = {u"health"_s, u"system"_s}},
        {.id = u"apps"_s, .title = u"Apps"_s, .subtitle = u"Apps and processes."_s},
        {.id = u"services"_s, .title = u"Services"_s, .subtitle = u"Services of systemd. View only."_s, .topics = {u"services"_s}},
        {.id = u"kernel"_s, .title = u"Kernel"_s, .subtitle = u"The processor time and memory that belong to no program."_s, .kinds = {u"kernel"_s},
         .cards = {u"kernel"_s, u"linux"_s}, .graphs = {u"kernel.usage"_s, u"kernel.memory.share"_s},
         .tables = {{u"Interrupt sources"_s, {u"kernel-interrupt"_s}, {u"kernel.interrupt.rate"_s, u"kernel.interrupt.share"_s}},
                    {u"Loaded modules"_s, {u"kernel-module"_s}, {u"module.size"_s, u"module.users"_s}}},
         .topics = {u"kernel"_s, u"system"_s}},
        {.id = u"cpu"_s, .title = u"Processor"_s, .subtitle = u"Activity, configuration and hardware."_s, .hardware = true, .kinds = {u"cpu"_s},
         .programs = Sort::Cpu, .style = Style::Cpu},
        {.id = u"memory"_s, .title = u"Memory"_s, .subtitle = u"What uses the memory, and which modules are installed."_s, .hardware = true,
         .kinds = {u"memory"_s}, .cards = {u"memory"_s, u"swap"_s, u"memory-hardware"_s}, .graphs = {u"memory.usage"_s, u"swap.usage"_s},
         .tables = {{u"Modules"_s, {u"memory-module"_s}, {u"memory.module.size"_s, u"memory.module.type"_s, u"memory.module.speed"_s}}},
         .programs = Sort::Memory, .style = Style::Memory},
        {.id = u"gpu"_s, .title = u"Graphics"_s, .subtitle = u"Activity, temperature and memory."_s, .hardware = true, .always = false,
         .kinds = {u"gpu"_s}, .cards = {u"gpu"_s}, .graphs = {u"gpu.usage"_s, u"gpu.usage.video"_s}, .programs = Sort::Gpu, .style = Style::Gpu},
        {.id = u"npu"_s, .title = u"Neural proc."_s, .subtitle = u"Power state and firmware."_s, .hardware = true, .always = false,
         .kinds = {u"npu"_s}, .cards = {u"npu"_s}, .graphs = {u"npu.usage"_s}, .style = Style::Gpu},
        {.id = u"storage"_s, .title = u"Storage"_s, .subtitle = u"Drives, volumes and their health."_s, .hardware = true, .kinds = {u"disk"_s},
         .cards = {u"disk"_s}, .graphs = {u"disk.busy"_s, u"disk.read.rate"_s, u"disk.write.rate"_s},
         .tables = {{u"Mounted volumes"_s, {u"volume"_s}, {u"volume.usage"_s, u"volume.used"_s, u"volume.total"_s, u"volume.format"_s}}},
         .topics = {u"health"_s}, .programs = Sort::Drive, .style = Style::Drive},
        {.id = u"network"_s, .title = u"Network"_s, .subtitle = u"Traffic of each adapter."_s, .hardware = true, .kinds = {u"net"_s, u"net-virtual"_s},
         .cards = {u"net"_s, u"net-virtual"_s}, .graphs = {u"net.receive.rate"_s, u"net.send.rate"_s}, .programs = Sort::Network, .style = Style::Network},
        {.id = u"bluetooth"_s, .title = u"Bluetooth"_s, .subtitle = u"The adapter and its devices."_s, .hardware = true, .always = false,
         .kinds = {u"bluetooth-adapter"_s}, .cards = {u"bluetooth-adapter"_s},
         .tables = {{u"Paired devices"_s, {u"bluetooth"_s, u"bluetooth-paired"_s}, {u"bluetooth.state"_s, u"battery.charge"_s}}}, .topics = {u"bluetooth"_s}},
        {.id = u"media"_s, .title = u"Camera, sound"_s, .subtitle = u"Microphones, sound outputs, cameras, and who uses them."_s, .hardware = true,
         .always = false, .kinds = {u"audio-output"_s, u"audio-input"_s, u"camera"_s},
         .tables = {{u"Outputs, microphones and cameras"_s, {u"audio-output"_s, u"audio-input"_s, u"camera"_s}, {u"media.state"_s}},
                    {u"Active streams"_s, {u"audio-playing"_s, u"audio-recording"_s, u"camera-user"_s}, {}}},
         .topics = {u"media"_s}},
        {.id = u"sensors"_s, .title = u"Fans, board"_s, .subtitle = u"Fan speeds, and what the motherboard measures."_s, .hardware = true, .always = false,
         .kinds = {u"sensor"_s}, .tables = {{u"Motherboard sensors"_s, {u"sensor"_s}, {}}}, .topics = {u"sensors"_s}},
        {.id = u"power"_s, .title = u"Battery"_s, .subtitle = u"Charge, power and health."_s, .hardware = true, .always = false,
         .kinds = {u"battery"_s, u"battery-device"_s}, .cards = {u"battery"_s, u"battery-device"_s}, .graphs = {u"battery.charge"_s}},
        {.id = u"connected"_s, .title = u"Devices"_s, .subtitle = u"Everything connected to the computer."_s, .hardware = true,
         .tables = {{u"USB"_s, {u"usb"_s}, {u"device.type"_s, u"device.maker"_s, u"device.driver"_s}},
                    {u"Displays"_s, {u"display"_s}, {u"display.connector"_s, u"display.mode"_s}},
                    {u"Built in (PCI)"_s, {u"pci"_s}, {u"device.type"_s, u"device.driver"_s}},
                    {u"Controls and board"_s, {u"control"_s, u"platform"_s}, {u"device.type"_s, u"device.maker"_s}}},
         .topics = {u"connected"_s, u"usb"_s}},
    };
    return pages;
}

}  // namespace argussweep::cli
