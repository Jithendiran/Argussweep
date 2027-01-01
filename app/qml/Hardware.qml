// What the app shows for each part of the computer: the one place that names pages, and what is on them.
//
// A page is only a description. DevicePage.qml shows it, with the same few components for every kind of hardware:
//     {title, subtitle, kinds, identity, blocks: [...]}        or, with tabs, {..., tabs: [{title, blocks: [...]}]}
// Each block names the file that draws it: "TilesBlock" is TilesBlock.qml. The fields of a block are explained at the top of
// that file. To add hardware, add an entry here; see "Adding hardware" in docs/ARCHITECTURE.md.
//
// `when` (of a block) and texts that depend on readings are functions of the page: page.read(metric, device) gives the
// value as text, empty when there is none. Nothing in here changes while the app runs, so no page is ever built again
// because a value is different.
pragma Singleton
import QtQuick
import io.github.jithendiran.Argussweep

QtObject {
    id: root

    // A text with a value in it, or nothing while the value is not known.
    function withValue(value: string, text: var): string { return value === "" ? "" : text(value); }

    // ---- The pages, in the order of the sidebar.
    // `system`: no part one can touch, listed above the hardware. `always`: every computer has it; the others have an entry
    // only when one of their `kinds` is there. `topics`: read as well as the topic of the page's own name.
    readonly property var pages: ({
        kernel: {
            title: i18n("Linux kernel"), subtitle: i18n("The processor time and memory that belong to no program."),
            system: true, always: true, kinds: ["kernel"], topics: ["cpu", "memory", "system"],
            identity: page => [root.withValue(page.read("kernel.modules"), count => i18n("%1 modules loaded", count)),
                               root.withValue(page.read("system.uptime", "cpu"), time => i18n("running for %1", time))],
            tabs: [
                {title: i18n("Activity"), blocks: [
                    {type: "TilesBlock", tiles: [
                        {metric: "kernel.usage", note: i18n("Of the whole processor")},
                        {metric: "kernel.memory", note: page => root.withValue(page.read("kernel.memory.share"), share => i18n("%1 of usable memory", share))},
                        {metric: "kernel.interrupts", title: i18n("Interrupts per second"), note: i18n("Devices and timers asking for attention")},
                        {metric: "kernel.switches", title: i18n("Task switches per second"), note: i18n("All processor threads together")}]},
                    {type: "ChartsBlock", charts: [
                        {title: i18n("What Linux itself uses"), subtitle: i18n("Share of the whole processor and of usable memory"), unit: "percent", zoom: true, wide: true,
                         lines: [{metric: "kernel.usage", tone: "cpu"}, {metric: "kernel.memory.share", tone: "memory"}]}]},
                    {type: "CardsBlock", cards: [
                        {title: i18n("Kernel activity counters"), metrics: ["kernel.usage.programs", "kernel.usage.devices", "kernel.interrupts", "kernel.switches",
                                                                          "kernel.starts", "kernel.files", "kernel.faults", "kernel.faults.major"]}]},
                    {type: "DevicesBlock", title: i18n("Interrupt sources"), folded: true, kinds: ["kernel-interrupt"], nameTitle: i18n("Source"),
                     sort: "kernel.interrupt.rate", descending: true, columns: [
                        {metric: "kernel.interrupt.thread", title: i18n("Mostly handled by"), text: true},
                        {metric: "kernel.interrupt.rate", title: i18n("Per second")}, {metric: "kernel.interrupt.share", title: i18n("Share"), meter: true}]},
                    {type: "ProgramsBlock", table: "kernel"}]},
                {title: i18n("Memory"), blocks: [
                    {type: "ShareBlock", title: i18n("Kernel memory"), total: "kernel.memory",
                     subtitle: page => root.withValue(page.read("kernel.memory"), size => i18n("The parts that add up to %1", size)),
                     parts: [{metric: "kernel.memory.freeable", tone: "cpu"}, {metric: "kernel.memory.objects", tone: "memory"},
                             {metric: "kernel.memory.drivers", tone: "gpu"}, {metric: "kernel.memory.pagetables", tone: "network"},
                             {metric: "kernel.memory.stacks", tone: "storage"}, {metric: "kernel.memory.percpu", tone: "npu"}]},
                    {type: "CardsBlock", cards: [
                        {title: i18n("Short of memory"), subtitle: i18n("What Linux had to do to find free memory"),
                         metrics: ["kernel.stalls", "kernel.oom_kills", "swap/swap.in.rate", "swap/swap.out.rate"], onlyKnown: true}]},
                    {type: "DevicesBlock", title: i18n("What the kernel keeps in memory"), subtitle: i18n("The kinds of records that take the most"),
                     kinds: ["kernel-cache"], nameTitle: i18n("What it holds"), sort: "kernel.cache.size", descending: true,
                     locked: i18n("Unlock the details to see what the kernel keeps in its memory."), columns: [
                        {metric: "kernel.cache.count", title: i18n("Records")}, {metric: "kernel.cache.size", title: i18n("Size")},
                        {metric: "kernel.cache.size", title: i18n("Share"), meter: true, of: "kernel.memory", id: "share", help: i18n("Its part of all memory the kernel uses.")}]}]},
                {title: i18n("Modules"), blocks: [
                    {type: "DevicesBlock", title: i18n("Loaded modules"), subtitle: i18n("Drivers and other parts of Linux, loaded when they were needed"),
                     kinds: ["kernel-module"], nameTitle: i18n("Module"), filter: true, sort: "module.size", descending: true, columns: [
                        {metric: "module.needed_by", title: i18n("Needed by"), text: true}, {metric: "module.users", title: i18n("Users")},
                        {metric: "module.size", title: i18n("Size")}]}]},
                {title: i18n("System"), blocks: [
                    {type: "CardsBlock", cards: [
                        {title: i18n("Build and startup"), device: "linux", sections: ["hardware", "configuration"]},
                        {title: i18n("Protection and limits"), device: "linux", sections: ["health"]}]}]}
            ]
        },
        cpu: {
            title: i18n("Processor"), subtitle: i18n("Activity, operating configuration and hardware details."), always: true, kinds: ["cpu"],
            identity: page => [root.withValue(page.read("cpu.cores"), count => i18n("%1 cores", count)), root.withValue(page.read("cpu.threads"), count => i18n("%1 threads", count)),
                               root.withValue(page.read("cpu.sockets"), count => i18np("%1 processor package", "%1 processor packages", Number(count)))],
            tabs: [
                {title: i18n("Activity"), blocks: [
                    {type: "TilesBlock", tiles: [
                        {metric: "cpu.usage", title: i18n("Processor usage"), note: i18n("Overall usage")},
                        {metric: "cpu.temperature", note: i18n("Reported by the processor")},
                        {metric: "cpu.frequency", title: i18n("Current speed"), note: i18n("Fastest thread")},
                        {metric: "system.pressure.cpu", note: i18n("Of the last 10 seconds")}]},
                    {type: "ChartsBlock", charts: [
                        {title: i18n("Processor activity"), subtitle: i18n("Share of processor time between readings"), unit: "percent", zoom: true, wide: true, lines: [
                            {metric: "cpu.usage", tone: "cpu", label: i18n("Busy overall")}, {metric: "cpu.usage.user", tone: "network", label: i18n("Apps")},
                            {metric: "cpu.usage.kernel", tone: "memory", label: i18n("Linux kernel")},
                            {metric: "cpu.usage.interrupts", tone: "gpu", label: i18n("Device interrupts")}, {metric: "cpu.iowait", tone: "storage", label: i18n("Waiting for drives")}]},
                        {title: i18n("Package power"), subtitle: i18n("The whole chip, including built-in graphics"), unit: "watts", lines: [{metric: "cpu.power", tone: "storage"}],
                         unanswered: i18n("Needs the helper that comes with the installed package")},
                        {title: i18n("Temperature"), subtitle: i18n("Reported by the processor"), unit: "celsius", lines: [{metric: "cpu.temperature", tone: "cpu"}]}]},
                    {type: "CardsBlock", cards: [
                        {title: i18n("How processor time is spent"), metrics: ["cpu.usage.user", "cpu.usage.kernel", "cpu.usage.interrupts", "cpu.iowait"]},
                        {title: i18n("System load and delays"), metrics: ["system.load", "system.pressure.cpu", "memory/system.pressure.memory", "system.pressure.io", "system.uptime"], onlyKnown: true}]},
                    {type: "ThreadsBlock", title: i18n("Activity by logical processor"), kinds: ["cpu-thread"], metric: "cpu.usage", tone: "cpu"},
                    {type: "ProgramsBlock", table: "cpu"}]},
                {title: i18n("Hardware"), blocks: [
                    {type: "CardsBlock", cards: [
                        {title: i18n("Operating configuration"), subtitle: i18n("Read-only settings reported by the system"),
                         metrics: ["cpu.frequency.driver", "cpu.governor", "cpu.energy_preference", "cpu.frequency"], sections: ["configuration"], more: [
                            {title: i18n("Frequency limits"), metrics: ["cpu.frequency.limit.low", "cpu.frequency.limit.high", "cpu.frequency.min"]}]},
                        {title: i18n("Processor properties"), sections: ["hardware"], more: [
                            {title: i18n("Identification"), metrics: ["cpu.vendor", "cpu.architecture", "cpu.family", "cpu.model", "cpu.stepping", "cpu.microcode", "cpu.virtualization"]},
                            {title: i18n("Cache"), metrics: ["cpu.cache.l1d", "cpu.cache.l1i", "cpu.cache.l2", "cpu.cache.l3"]}]}]}]}
            ],
            topics: ["memory"]
        },
        memory: {
            title: i18n("Memory"), subtitle: i18n("See what uses the memory, and which modules are installed."), always: true, kinds: ["memory"],
            tabs: [
                {title: i18n("Usage"), blocks: [
                    {type: "TilesBlock", tiles: [
                        {metric: "memory.used", title: i18n("In use"),
                         note: page => page.read("memory.usage") === "" ? "" : i18nc("how full the memory is", "%1 of %2 usable", page.read("memory.usage"), page.read("memory.total"))},
                        {metric: "memory.available", title: i18n("Available"), note: i18n("Includes reclaimable cache")},
                        {metric: "swap.used", device: "swap", title: i18n("Swap used"), note: page => root.withValue(page.read("swap.total", "swap"), size => i18n("of %1 swap", size))},
                        {metric: "system.pressure.memory", note: i18n("Of the last 10 seconds")}]},
                    {type: "ChartsBlock", charts: [
                        {title: i18n("Memory usage over time"), subtitle: i18n("Memory in use across the system"), unit: "percent", wide: true, lines: [{metric: "memory.usage", tone: "memory"}]}]},
                    {type: "ShareBlock", title: i18n("Memory distribution"), subtitle: i18n("How usable memory is divided"), total: "memory.total", parts: [
                        {metric: "memory.apps", tone: "memory", page: "processes"}, {metric: "memory.kernel", tone: "cpu", page: "kernel", tab: 1},
                        {metric: "memory.shared", tone: "gpu"}, {metric: "memory.cached", tone: "network"}, {metric: "memory.unused", tone: ""}]},
                    {type: "CardsBlock", cards: [
                        {title: i18n("Memory pressure and writeback"), metrics: ["system.pressure.memory", "memory.dirty", "memory.writeback"]}]},
                    {type: "ProgramsBlock", table: "memory"}]},
                {title: i18n("Swap"), blocks: [
                    {type: "TilesBlock", tiles: [
                        {metric: "swap.used", device: "swap", title: i18n("Swap in use"),
                         note: page => page.read("swap.usage", "swap") === "" ? "" : i18nc("how full the swap is", "%1 of %2", page.read("swap.usage", "swap"), page.read("swap.total", "swap"))},
                        {metric: "swap.in.rate", device: "swap"}, {metric: "swap.out.rate", device: "swap"}]},
                    {type: "ChartsBlock", charts: [
                        {title: i18n("Swap usage over time"), unit: "percent", wide: true, lines: [{metric: "swap.usage", device: "swap", tone: "memory"}]}]},
                    {type: "NoteBlock", title: i18n("How swap is counted"),
                     text: i18n("Swap is space Linux uses for memory contents, on a drive or in compressed memory. The figures of single programs may leave out swap they share.")},
                    {type: "ProgramsBlock", table: "swap"}]},
                {title: i18n("Hardware"), blocks: [
                    {type: "CardsBlock", cards: [
                        {title: i18n("Memory configuration"), subtitle: i18n("Settings reported by the platform"), device: "memory-hardware",
                         metrics: ["memory.module.speed", "memory.module.rated_speed", "memory.module.type", "memory.slots.used", "memory.slots.total"],
                         sections: ["hardware", "configuration"]},
                        {title: i18n("Module properties"), pick: ["memory-module"], pickTitle: i18n("Memory slot"), sections: ["hardware", "configuration"], more: [
                            {title: i18n("Identification and capabilities"),
                             metrics: ["memory.module.part", "memory.module.form", "memory.module.detail", "memory.module.technology"]}]}]},
                    {type: "DevicesBlock", title: i18n("Module temperature"), kinds: ["part-sensor"], types: ["memory"], nameTitle: i18n("Sensor"), optional: true, columns: [
                        {metric: "sensor.temperature", title: i18n("Temperature")}]}]}
            ],
            topics: ["sensors", "memory-reads"]
        },
        gpu: {
            title: i18n("Graphics"), subtitle: i18n("Graphics activity, temperature and memory use."), kinds: ["gpu"], pickTitle: i18n("Graphics device"),
            blocks: [
                {type: "TilesBlock", tiles: [
                    {metric: "gpu.usage", title: i18n("Graphics usage")}, {metric: "gpu.temperature"},
                    // Only built-in graphics report this voltage of the chip they share with the processor.
                    {metric: "gpu.power", note: page => root.withValue(page.read("gpu.power"), () => page.read("gpu.voltage.northbridge") !== ""
                        ? i18n("Can include the whole chip") : i18n("Reported by the graphics driver"))},
                    {metric: "gpu.shared.used", note: page => root.withValue(page.read("gpu.shared.total"), size => i18n("of up to %1", size))}]},
                {type: "ChartsBlock", charts: [
                    {title: i18n("Graphics activity"), unit: "percent", wide: true, lines: [{metric: "gpu.usage", tone: "gpu"}, {metric: "gpu.usage.video", tone: "network"}]},
                    {title: i18n("Reserved memory in use"), subtitle: page => root.withValue(page.read("gpu.vram.total"), size => i18n("of %1", size)), unit: "bytes", lines: [{metric: "gpu.vram.used", tone: "gpu"}]},
                    {title: i18n("Shared memory in use"), subtitle: page => root.withValue(page.read("gpu.shared.total"), size => i18n("of up to %1", size)), unit: "bytes", lines: [{metric: "gpu.shared.used", tone: "memory"}]}]},
                {type: "CardsBlock", cards: [
                    {title: i18n("Operating configuration"), metrics: ["device.driver", "device.module", "gpu.frequency", "link.speed"], sections: ["configuration"], more: [
                        {title: i18n("Voltage readings"), metrics: ["gpu.voltage", "gpu.voltage.northbridge"], onlyKnown: true}]},
                    {title: i18n("Graphics hardware"), sections: ["hardware"]}]},
                {type: "ProgramsBlock", table: "gpu"}
            ]
        },
        npu: {
            title: i18n("Neural processor"), subtitle: i18n("Power state, firmware and the programs that have it open."), kinds: ["npu"],
            blocks: [
                {type: "TilesBlock", tiles: [
                    {metric: "npu.state", title: i18n("Power state")}, {metric: "npu.active_time"},
                    {metric: "npu.usage", title: i18n("Utilization"), note: page => page.read("npu.usage") === "" ? i18n("The driver reports time awake only") : ""}]},
                {type: "CardsBlock", cards: [{title: i18n("Driver and firmware"), sections: ["configuration", "hardware"]}]},
                {type: "ProgramsBlock", table: "npu"}
            ]
        },
        storage: {
            title: i18n("Storage"), subtitle: i18n("Activity, volumes and health of the selected drive."), always: true, kinds: ["disk"], pickTitle: i18n("Drive"),
            topics: ["health", "cpu", "memory"],
            blocks: [
                {type: "TilesBlock", tiles: [
                    {metric: "disk.busy"},
                    {metric: "disk.read.rate", note: page => root.withValue(page.read("link.speed.max"), speed => i18n("of up to %1", speed))},
                    {metric: "disk.write.rate", note: page => root.withValue(page.read("link.speed.max"), speed => i18n("of up to %1", speed))},
                    {metric: "system.pressure.io", device: "cpu", note: i18n("All drives, last 10 seconds")}]},
                {type: "ChartsBlock", charts: [
                    {title: i18n("Drive throughput"), subtitle: i18n("Read and write rates of the selected drive"), unit: "bytes/s",
                     lines: [{metric: "disk.read.rate", tone: "storage"}, {metric: "disk.write.rate", tone: "cpu"}],
                     more: {title: i18n("Read and written since startup"), sections: ["total"]}},
                    {title: i18n("Drive active time"), subtitle: i18n("Share of time the drive had a request in progress"), unit: "percent", lines: [{metric: "disk.busy", tone: "storage"}]}]},
                {type: "NoteBlock", when: page => page.type === "ram", title: i18n("Compressed swap"), text: i18n("This device keeps swap in compressed memory."), open: true,
                 action: i18n("What is in swap"), page: "memory", tab: 1},
                {type: "HealthBlock"},
                {type: "CardsBlock", cards: [
                    {title: i18n("Operating configuration"), metrics: ["disk.node", "disk.partition_table", "disk.removable"], sections: ["configuration"]},
                    {title: i18n("Drive hardware"), metrics: ["disk.kind", "disk.size", "disk.maker", "disk.model", "disk.bus"], sections: ["hardware"], more: [
                        {title: i18n("Firmware and other sensors"), metrics: ["disk.firmware", "disk.temperature"], kinds: ["disk-sensor"]}]}]},
                {type: "DevicesBlock", title: i18n("Mounted volumes"), kinds: ["volume"], ofPage: true, optional: true, nameTitle: i18n("Mount point"), columns: [
                    {metric: "volume.label", title: i18n("Label"), text: true}, {metric: "volume.format", title: i18n("File system"), text: true},
                    {metric: "volume.total", title: i18n("Size")}, {metric: "volume.used", title: i18nc("space on a volume", "Used")}, {metric: "volume.free", title: i18n("Free")},
                    {metric: "volume.usage", title: i18n("Used %"), meter: true, level: true}]},
                {type: "ProgramsBlock", table: "disk", when: page => page.type !== "ram"}
            ]
        },
        network: {
            title: i18n("Network"), subtitle: i18n("See traffic by adapter and find the apps using it."), always: true, kinds: ["net", "net-virtual"], pickTitle: i18n("Network adapter"),
            state: "net.state",
            blocks: [
                {type: "ChartsBlock", charts: [
                    {title: i18n("Adapter traffic"), subtitle: i18n("All traffic measured on this adapter"), unit: "net-bytes/s", wide: true, values: true,
                     lines: [{metric: "net.receive.rate", tone: "network", note: page => root.withValue(page.read("net.link_speed.receive"), speed => i18n("of up to %1", speed))},
                             {metric: "net.send.rate", tone: "storage", note: page => root.withValue(page.read("net.link_speed"), speed => i18n("of up to %1", speed))}],
                     more: {title: i18n("Traffic totals and packet errors"), sections: ["total"]}}]},
                {type: "CardsBlock", cards: [
                    {title: i18n("Connection configuration"), metrics: ["net.state", "net.link_speed", "net.address", "net.address6", "net.mtu"]},
                    {title: i18n("Adapter hardware"), metrics: ["device.driver", "device.module", "net.hardware_address", "net.temperature"], sections: ["hardware"]}]},
                {type: "ProgramsBlock", table: "net"},
                {type: "UnlinkedBlock"}
            ]
        },
        bluetooth: {
            title: i18n("Bluetooth"), subtitle: i18n("The adapter and its devices."), kinds: ["bluetooth-adapter"], pickTitle: i18n("Adapter"),
            identity: page => [root.withValue(page.read("bluetooth.version"), version => i18n("Bluetooth %1", version))],
            blocks: [
                {type: "TilesBlock", tiles: [
                    {metric: "bluetooth.power"},
                    {metric: "bluetooth.connected", title: i18n("Connected devices"), note: page => root.withValue(page.read("bluetooth.paired"), count => i18n("%1 paired", count))},
                    {metric: "bluetooth.send.rate"}, {metric: "bluetooth.receive.rate"}]},
                {type: "ChartsBlock", charts: [
                    {title: i18n("Adapter traffic"), subtitle: i18n("All devices together"), unit: "net-bytes/s", wide: true,
                     lines: [{metric: "bluetooth.receive.rate", tone: "network"}, {metric: "bluetooth.send.rate", tone: "storage"}],
                     more: {title: i18n("Traffic totals since power-on"), sections: ["total"]}}]},
                {type: "DevicesBlock", title: i18n("Paired devices"), subtitle: i18n("Select a device to see its details."), kinds: ["bluetooth", "bluetooth-paired"], ofPage: true, inspect: true,
                 nameTitle: i18n("Device"), empty: i18n("No device is paired"), columns: [
                    {role: "type", title: i18n("Kind"), text: true, help: i18n("What sort of device it is.")}, {metric: "bluetooth.state", title: i18n("State"), text: true}, {metric: "bluetooth.profile", title: i18n("Profile in use"), text: true},
                    {metric: "bluetooth.codec", title: i18n("Codec"), text: true}, {metric: "battery.charge", title: i18n("Battery")}]},
                {type: "CardsBlock", cards: [
                    {title: i18n("Operating configuration"), sections: ["configuration"]},
                    {title: i18n("Adapter hardware"), sections: ["hardware"], more: [{title: i18n("Services offered by this adapter"), metrics: ["bluetooth.services"]}]}]}
            ]
        },
        media: {
            title: i18n("Camera and sound"), subtitle: i18n("Microphones, sound outputs, cameras, and who is using them."),
            kinds: ["audio-output", "audio-input", "camera"], noPicker: true,
            blocks: [
                {type: "DevicesBlock", title: i18n("Outputs, microphones and cameras"), kinds: ["audio-output", "audio-input", "camera"], nameTitle: i18n("Device"), columns: [
                    {role: "kind", title: i18n("Kind"), text: true, help: i18n("What sort of device it is.")}, {metric: "media.state", title: i18n("State"), text: true}]},
                {type: "DevicesBlock", title: i18n("Active streams"), kinds: ["audio-playing", "audio-recording", "camera-user"], nameTitle: i18n("App"),
                 empty: i18n("No program is playing, recording or using a camera"), columns: [
                    {role: "kind", title: i18n("What it does"), text: true, help: i18n("Playing, recording or using a camera.")}, {metric: "media.device", title: i18n("Device"), text: true}, {metric: "media.state", title: i18n("State"), text: true}]},
                {type: "NoteBlock", title: i18n("What this page can show"),
                 text: i18n("PipeWire names the browser, but not the website inside it. Programs that open a camera directly are marked with a camera in the list of processes.")},
                {type: "ProgramsBlock", table: "media"}
            ]
        },
        sensors: {
            title: i18n("Fans and board"), subtitle: i18n("Fan speeds, and what the motherboard measures by itself."), kinds: ["sensor"], noPicker: true,
            blocks: [{type: "FansBlock"},
                {type: "DevicesBlock", title: i18n("Motherboard sensors"), kinds: ["sensor"], nameTitle: i18n("Sensor"), columns: [{role: "mainValue", title: i18n("Value"), help: i18n("What the sensor measures now.")}]}]
        },
        power: {
            title: i18n("Battery"), subtitle: i18n("Charge, power, health and charge cycles."), kinds: ["battery", "battery-device"], pickTitle: i18n("Battery"),
            blocks: [
                {type: "ChartsBlock", charts: [
                    {title: i18n("Charge"), subtitle: page => page.read("battery.state"), unit: "percent", lines: [{metric: "battery.charge", tone: "power"}]},
                    {title: i18n("Power"), subtitle: i18n("Into or out of the battery"), unit: "watts", optional: true, lines: [{metric: "battery.power", tone: "storage"}]}]},
                {type: "CardsBlock", cards: [{title: i18n("Battery health"), metrics: ["battery.health", "battery.cycles"], sections: ["health", "hardware"], onlyKnown: true}]},
                {type: "ProgramsBlock", table: "battery", when: page => page.kind === "battery"}
            ]
        }
    })

    // ---- The tables of programs. `columns`: in the order of their importance, `extra`: can be added by the user.
    // `admin`: Linux shows this of other users' programs to the administrator only. `byDevice`: only the programs that use
    // the device chosen on the page, with their figures for it alone.
    readonly property var tables: ({
        kernel: {title: i18n("Busiest kernel threads"), subtitle: i18n("Parts of Linux itself. View only."), show: ProcessModel.KernelThreads, grouped: false, sort: ProcessModel.ByCpu,
                 columns: ["cpu", "state", "pid"], extra: ["priority"], icons: false},
        cpu: {title: i18n("What uses the processor"), subtitle: i18n("Visible apps and processes, ordered by processor use."), sort: ProcessModel.ByCpu,
              columns: ["cpu", "threads", "state", "user"], extra: ["priority", "pid"]},
        memory: {title: i18n("Apps using memory"), subtitle: i18n("Memory in RAM, and how fast each program fetches data from it. Shared memory counts for each program that uses it."), sort: ProcessModel.ByMemory,
                 columns: ["memory", "memoryRead", "swap", "user"], extra: ["pid"]},
        swap: {title: i18n("What is in swap"), subtitle: i18n("Programs with memory in swap."), show: ProcessModel.UsesSwap, sort: ProcessModel.BySwap, columns: ["swap", "memory", "user"],
               extra: ["pid"], empty: i18n("Nothing is in swap")},
        gpu: {title: i18n("Apps using this graphics device"), subtitle: i18n("Their share of the graphics and the memory they keep there. Graphics drivers do not report how much data each program moves."), byDevice: true, sort: ProcessModel.ByGpu,
              columns: ["gpu", "gpuReserved", "gpuShared", "gpuMemory", "user"], extra: ["pid"], admin: true, empty: i18n("No program uses this graphics device")},
        npu: {title: i18n("Programs with the neural processor open"), subtitle: i18n("The driver does not say how busy each of them keeps it."), show: ProcessModel.UsesNpu, sort: ProcessModel.ByName,
              columns: ["user", "pid"], admin: true, empty: i18n("No program has the neural processor open")},
        disk: {title: i18n("Programs with files open on this drive"),
               subtitle: i18n("Open files are on this drive. Read and write are each program's total over all drives. What a program writes reaches the drive some seconds later."), byDevice: true, sort: ProcessModel.ByRead,
               columns: ["openFiles", "readRate", "writeRate", "readTotal", "writeTotal"], extra: ["user", "pid"], admin: true, empty: i18n("No program has a file open on this drive")},
        net: {title: i18n("Apps using this adapter"), subtitle: i18n("Connections through this adapter, and their TCP traffic. Linux does not count UDP, which much of the web uses today (QUIC)."), byDevice: true,
              sort: ProcessModel.ByReceive, columns: ["receive", "send", "connections"], extra: ["user", "pid"], admin: true, empty: i18n("No program has a connection through this adapter")},
        media: {title: i18n("Programs using sound or cameras"), show: ProcessModel.UsesMedia, sort: ProcessModel.ByName, columns: ["user", "pid"], admin: true,
                empty: i18n("No program is playing, recording or using a camera")},
        battery: {title: i18n("Processor use by app"), subtitle: i18n("Linux does not measure the power of each program. What keeps the processor busy uses the most."), sort: ProcessModel.ByCpu,
                  columns: ["cpu", "gpu", "user"], extra: ["pid"]}
    })

    // ---- The groups of the page "Connected devices", in this order. `page`: where that kind has a page of its own. `detail`:
    // the reading that says the most about it in one word. `icon`: for a device that does not say more exactly what it is.
    readonly property var connected: [
        {title: i18n("Displays"), kind: "display", detail: "display.connector", icon: "screen"}, {title: i18n("Neural processor"), kind: "npu", detail: "npu.state", icon: "npu", page: "npu"},
        {title: i18n("USB"), kind: "usb", detail: "usb.speed", icon: "usb"}, {title: i18n("Bluetooth"), kind: "bluetooth", detail: "bluetooth.state", icon: "bluetooth", page: "bluetooth"}, {title: i18n("Thunderbolt"), kind: "thunderbolt", icon: "thunderbolt"},
        {title: i18n("Drives"), kind: "disk", detail: "disk.size", icon: "storage", page: "storage"}, {title: i18n("Network adapters"), kind: "net", detail: "net.state", icon: "network", page: "network"},
        {title: i18n("Cameras"), kind: "camera", detail: "media.state", icon: "camera", page: "media"}, {title: i18n("Microphones"), kind: "audio-input", detail: "media.state", icon: "microphone", page: "media"},
        {title: i18n("Sound outputs"), kind: "audio-output", detail: "media.state", icon: "media", page: "media"}, {title: i18n("Other input devices"), kind: "input", icon: "connected"},
        {title: i18n("Buttons and built-in controls"), kind: "control", icon: "mainboard"}, {title: i18n("Motherboard and firmware"), kind: "platform", icon: "mainboard"},
        {title: i18n("PCI hardware"), kind: "pci", icon: "mainboard"}]

    // The page where a kind of device has more about it; empty: none.
    function pageOf(kind: string): string { return kind === "bluetooth-paired" ? "bluetooth" : connected.find(group => group.kind === kind)?.page ?? ""; }
    // What a device is, in words.
    function typeName(kind: string, type: string): string {
        return kindNames[kind] ?? looks[type]?.name ?? connected.find(group => group.kind === kind)?.title ?? "";
    }
    // Whose service it is.
    function ownerName(scope: string): string { return scope === "user" ? i18n("You") : i18n("The computer"); }

    // The few values a drive's health card shows; the drive's details have the rest.
    readonly property var healthMetrics: ["disk.uncorrectable", "disk.reallocated", "disk.pending", "disk.media_errors", "disk.life_left", "disk.spare",
                                          "disk.unsafe_shutdowns", "disk.temperature", "disk.power_on", "disk.power_cycles"]

    // ---- Names and icons
    readonly property var kindNames: ({
        "camera": i18n("Camera"), "audio-input": i18n("Microphone or line in"), "audio-output": i18n("Sound output"),
        "npu": i18n("Neural processor"), "display": i18n("Display"), "pci": i18n("PCI device"), "platform": i18n("Built in"),
        "control": i18n("Control"), "input": i18n("Input device"), "audio-playing": i18n("Playing sound"), "audio-recording": i18n("Recording sound"), "camera-user": i18n("Using the camera")
    })

    // What one thing is, by the code in its reading "device.type": its own icon, the colour of the part it belongs to,
    // and a name where the device's own name may not say it.
    readonly property var looks: ({
        "processor": {glyph: "cpu", tone: "cpu"}, "graphics": {glyph: "gpu", tone: "gpu"}, "memory": {glyph: "memory", tone: "memory"},
        "mainboard": {glyph: "mainboard", tone: "sensors"},
        "drive": {glyph: "storage", tone: "storage", name: i18n("Drive")}, "ssd": {glyph: "storage", tone: "storage", name: i18n("SSD")},
        "nvme": {glyph: "nvme", tone: "storage", name: i18n("NVMe drive")},
        "harddisk": {glyph: "harddisk", tone: "storage", name: i18n("Hard disk")}, "ram": {glyph: "memory", tone: "storage", name: i18n("Compressed memory")},
        "usbdrive": {glyph: "usbdrive", tone: "storage", name: i18n("USB storage")},
        "wifi": {glyph: "wifi", tone: "network", name: i18n("Wi-Fi")}, "ethernet": {glyph: "ethernet", tone: "network", name: i18n("Ethernet")},
        "virtual": {glyph: "tunnel", tone: "network", name: i18n("Virtual")},
        "keyboard": {glyph: "keyboard", tone: "usb", name: i18n("Keyboard")}, "mouse": {glyph: "mouse", tone: "usb", name: i18n("Mouse")},
        "bluetooth": {glyph: "bluetooth", tone: "usb", name: i18n("Bluetooth adapter")}, "hub": {glyph: "hub", tone: "usb", name: i18n("USB hub")},
        "printer": {glyph: "printer", tone: "usb", name: i18n("Printer")}, "phone": {glyph: "phone", tone: "usb", name: i18n("Phone or camera")},
        "audio": {glyph: "media", tone: "usb", name: i18n("Sound device")}, "headset": {glyph: "media", tone: "media", name: i18n("Headphones")},
        "other": {glyph: "usb", tone: "usb"},
        "camera": {glyph: "camera", tone: "media", name: i18n("Camera")}, "microphone": {glyph: "microphone", tone: "media"},
        "speaker": {glyph: "media", tone: "media", name: i18n("Speaker")}, "screen": {glyph: "screen", tone: "media", name: i18n("Display")},
        "bluetooth-device": {glyph: "bluetooth", tone: "usb"}, "pci": {glyph: "mainboard", tone: "usb"},
        "thunderbolt": {glyph: "thunderbolt", tone: "usb"}, "input": {glyph: "connected", tone: "usb"},
        "control": {glyph: "mainboard", tone: "usb"}
    })
    // The code for a device of PipeWire, which describes it by its kind and name only.
    function mediaType(kind: string, name: string): string {
        if (kind === "audio-output" || kind === "audio-playing")
            return /HDMI|DisplayPort/.test(name) ? "screen" : "speaker";
        return ({"audio-input": "microphone", "audio-recording": "microphone", "camera": "camera", "camera-user": "camera"})[kind] ?? "";
    }

    // The desktop's names for our icons. A part that is not here always has our own drawing.
    readonly property var themeIcons: ({
        overview: "view-dashboard", apps: "view-list-details", program: "application-x-executable",
        processes: "utilities-system-monitor", services: "preferences-system-services", kernel: "utilities-terminal",
        cpu: "cpu", memory: "memory", gpu: "video-display", connected: "preferences-desktop-peripherals",
        storage: "drive-harddisk", nvme: "drive-harddisk", harddisk: "drive-harddisk", usbdrive: "drive-removable-media-usb",
        network: "network-wired", wifi: "network-wireless", ethernet: "network-wired", tunnel: "network-vpn",
        media: "audio-volume-medium", sensors: "temperature-normal", power: "battery", usb: "drive-removable-media-usb",
        mainboard: "computer", screen: "video-display", keyboard: "input-keyboard", mouse: "input-mouse",
        bluetooth: "network-bluetooth", hub: "drive-removable-media-usb", printer: "printer", phone: "smartphone",
        camera: "camera-web", microphone: "audio-input-microphone", thunderbolt: "thunderbolt",
        lock: "object-locked", unlock: "object-unlocked", group: "view-list-tree", filter: "view-filter", columns: "view-table-of-contents-ltr",
        menu: "application-menu", settings: "settings-configure", about: "help-about"
    })
    // The selected theme draws ordinary controls. A bundled drawing is used only when the theme has no equivalent.
    function iconName(name: string): string {
        const own = "argussweep_" + name;
        return (Session.iconRevision, name in themeIcons ? Session.themedIcon(themeIcons[name], own) : Session.themedIcon(own, "application-x-executable"));
    }
}
