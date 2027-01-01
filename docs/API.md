# Argussweep: the D-Bus interface

For programs in any language: GTK, Qt, Python, a web backend. This is version 1 of the interface. Calls, ids and types that exist
do not change; a change that would break a program gets a new interface name (`Monitor2`). New topics, kinds and readings can
appear at any time, so ignore what you do not know.

## Service `io.github.jithendiran.Argussweep.Monitor1`

Session bus, object `/io/github/jithendiran/Argussweep/Monitor1`, interface `io.github.jithendiran.Argussweep.Monitor1`. D-Bus starts it when it is called. It has your rights.

| Call | In | Out |
|---|---|---|
| `Describe` | | `u` version, `a(sssssss)` id, label, unit, access, section, source, explanation of every reading |
| `Subscribe` | `u` ms, `as` topics | `u` the interval in use (500 to 10,000 ms) |
| `Unsubscribe` | | |
| `GetDevices` | `as` topics | `t` sample number, `a(ssssa(syv))` devices |
| `GetProcesses` | | `t` sample number, `a(utuusssuidtddduttttudda(sddu))` processes |
| `GetProcessDetails` | `u` pid, `t` start | `a(syv)` readings |
| `GetProcessList` | `u` pid, `t` start, `s` list | `as` columns, `aas` rows, `b` cut at 2,000 rows |
| `ControlProcess` | `u` pid, `t` start, `s` action, `s` argument | |
| `GetDiagnostics` | | `t` memory in bytes, `u` clients, `u` interval in ms, `a(stdd)` topic, samples, last ms, longest ms |

Signal `Sampled(t number)`: new values are ready. It goes to subscribers only.

**Use it like this:** `Describe` once; `Subscribe` with the topics you show; on every `Sampled` call `GetDevices` or `GetProcesses`;
call `Subscribe` again when your page changes; `Unsubscribe` when nobody looks. If your program ends, the service notices.
Without a subscription there are no values.

**Topics:** `cpu memory gpu npu storage network sensors power usb media processes services kernel connected bluetooth health system memory-reads`

`memory-reads` has no devices: while it is subscribed together with `processes`, each process has the entry "memory" in its last
field, with the bytes per second it fetches from RAM. It costs counters for each thread, so ask for it only where it is shown.

**Device** `(ssssa(syv))`: id, kind, id of the device it is part of (or empty), name, readings. The reading `device.type`, where there
is one, is a short code to choose an icon by: `processor graphics memory mainboard drive ssd nvme harddisk ram usbdrive wifi ethernet
virtual keyboard mouse headset bluetooth bluetooth-device hub camera audio printer phone other screen pci thunderbolt input control`.
`control` is a button or another control built into the computer (power button).

**Kinds of devices in each topic:**

| Topic | Kinds |
|---|---|
| `cpu` | `cpu`, `cpu-thread` |
| `memory` | `memory`, `swap`, `memory-hardware`, `memory-module`, `memory-slot` |
| `gpu`, `npu`, `usb` | `gpu`; `npu`; `usb` |
| `storage` | `disk`, `volume`, `disk-sensor` |
| `health` | `drive-health`, `drive-value` |
| `network` | `net`, `net-virtual` |
| `bluetooth` | `bluetooth-adapter`, `bluetooth`, `bluetooth-paired`, `bluetooth-status` |
| `sensors` | `sensor`, `part-sensor`, `sensor-chip` |
| `power` | `battery`, `battery-device` |
| `media` | `audio-input`, `audio-output`, `camera`, `audio-playing`, `audio-recording`, `camera-user` |
| `services` | `service`, `service-status` |
| `kernel` | `kernel`, `kernel-interrupt` |
| `system` | `linux`, `kernel-module` |
| `connected` | `display`, `pci`, `platform`, `thunderbolt`, `input`, `control` |

`Describe` names the section of each reading: `live`, `total`, `configuration`, `hardware`, `health`, `process` or `internal`.
The helper's `GetHardware` returns the kind `cpu-power`, and `GetKernelMemory` the kind `kernel-cache`.
A program that does not know a kind can still show its readings in these groups.

The sensors topic includes one `sensor-chip` record for each chip, which its sensors name as their parent. A sensor of the
motherboard has the kind `sensor`; one inside another part (a drive, the processor, a memory module) has `part-sensor`.
The health topic includes one `drive-health` record, `health:NAME` with parent `disk:NAME`, for each drive UDisks2 reads
SMART values from. `disk.health` is a short English sentence and `disk.health_level` is 0 (good), 1 (watch) or 2 (back up
now); until the drive has answered, `disk.health` has status 1. Each line of the drive's own table follows as a
`drive-value` record with parent `health:NAME`: `disk.raw.count`, `.time`, `.temperature` or `.bytes`, and for SATA drives
`disk.raw.score` and `disk.raw.limit`. Some makers number and name these differently.
A neural processor is in the `npu` topic only, not also as a PCI device in `connected`.
The services topic includes `service:status`, whose `service.state` reading says whether the initial list is waiting,
available, or failed. Its kind is `service-status`; actual service entries have kind `service`.
The memory topic includes a `memory-hardware` summary and one `memory-module` record for each module when udev has the
firmware's table; a slot without a module has the kind `memory-slot`.
The bluetooth topic holds only `bluetooth:status` (kind `bluetooth-status`, status 1) until BlueZ has answered.

**Reading** `(syv)`: id, status, value. The value only counts when the status is 0.

| Status | Meaning |
|---|---|
| 0 | the value is good |
| 1 | waiting for a sample or an initial result |
| 2 | needs administrator access: ask the helper |
| 3 | this hardware or driver does not report it |
| 4 | could not be read this time |

**Units** are always the base unit: `text percent bytes bytes/s bits/s hertz celsius watts volts seconds rpm count`.
**Access:** `anyone`; `private` (yours, but hide it on the screen until asked: command lines); `admin` (only the helper has it).

**Process** `(utuusssuidtddduttttudda(sddu))`: pid, start, parent pid, effective user id, name, app, state letter, threads, nice, processor % of the
whole computer, memory in bytes, bytes read from drives per second, bytes written per second, graphics %, flags, memory moved to
swap, bytes read and written since it started, graphics memory, connections to other computers, bytes received per second, bytes
sent per second, and the list of devices it uses.

**Device use** `(sddu)`: device id and three numbers whose meaning depends on the kind of device.

| Device id | first | second | count |
|---|---|---|---|
| `net:NAME` | bytes received per second | bytes sent per second | connections to other computers |
| `volume:MAJOR:MINOR` | 0 | 0 | files open on it |
| `gpu:cardN` | usage in % | graphics memory in bytes | 0 |
| `gpu-memory:cardN` | of that memory, bytes reserved for graphics | bytes shared from RAM | 0 |

The ids are those of the devices. A drive is used through its volumes: they name the drive as the device they are part of. Linux does
not count bytes per process and drive; the read and write speeds of a process are totals over all drives.

Network speed counts TCP only: Linux counts nothing for UDP, so QUIC (much of the web) is missing. A connection shared by several
processes is counted once. Connections inside this computer are left out.
`app` is the id of a menu entry, `unit:NAME.service` for a service, or empty.
`start` is part of the identity: pass both numbers back exactly as received. It is a 64-bit number; in JavaScript keep it as text.

| Flag | Meaning |
|---|---|
| 1 | a thread of Linux itself |
| 2 | speeds need a second sample |
| 4 | Linux hides its drive use without administrator access |
| 8 | Linux hides which devices it uses without administrator access |
| 16 / 32 / 64 | has a camera / the graphics / the neural processor open |
| 128 | has a connection that can reach other computers |
| 256 | its reads from RAM are counted: the entry "memory" in its last field |
| 512 | Linux does not let this user count its reads from RAM |

**Lists:** `threads files connections environment limits`

**Actions:** `quit`, `force-quit`, `pause`, `resume`, `set-priority` (argument: nice value, -20 to 19), `set-threads` (argument: for
example `0-3,6`).

**Errors:** `io.github.jithendiran.Argussweep.Monitor1.Error.` followed by `ProcessGone` (it ended), `NeedsAdmin`, `Refused` (Linux itself and process 1),
`InvalidArgument`, `Failed`.

## Helper `io.github.jithendiran.Argussweep.Helper1`

System bus, object `/io/github/jithendiran/Argussweep/Helper1`. Runs as root, started on demand. Every call asks polkit. For the calls
that need a password, allow interactive authorization so that the password window can appear, and use a long timeout. Your program
never sees the password. `GetHardware` needs no password: any program of the person logged in at the computer may call it, and the helper
reads anew at most every second. `GetKernelMemory` needs the password, like the processes, and reads anew at most every 2 seconds.

| Call | polkit action |
|---|---|
| `Unlock`: only asks, so that a window can offer it | `io.github.jithendiran.Argussweep.Helper1.read` |
| `GetProcessDetails`, `GetProcessList`: as above, for any process | `io.github.jithendiran.Argussweep.Helper1.read` |
| `GetProcesses` → `a(utuusssuidtddduttttudda(sddu))`: as above, with what Linux hides from users | `io.github.jithendiran.Argussweep.Helper1.read` |
| `GetProcessesWithMemoryReads` → the same type: also what each process fetches from RAM | `io.github.jithendiran.Argussweep.Helper1.read` |
| `GetKernelMemory` → `a(ssssa(syv))`: the 12 kinds of records that take the most of the kernel's memory | `io.github.jithendiran.Argussweep.Helper1.read` |
| `GetHardware` → `a(ssssa(syv))`: processor power | `io.github.jithendiran.Argussweep.Helper1.hardware` |
| `ControlProcess`: as above, for any process | `io.github.jithendiran.Argussweep.Helper1.control` |

Further errors: `io.github.jithendiran.Argussweep.Helper1.Error.Cancelled` (the password window was closed), `.NeedsAdmin` (refused), `.Failed`.

## Examples

Shell:

```
argussweepctl devices cpu gpu
argussweepctl process 1234 connections
busctl --user call io.github.jithendiran.Argussweep.Monitor1 /io/github/jithendiran/Argussweep/Monitor1 io.github.jithendiran.Argussweep.Monitor1 Describe
```

Python (with `python3-dbus-next`; any D-Bus library works):

```python
import asyncio
from dbus_next.aio import MessageBus

async def main():
    bus = await MessageBus().connect()
    path, name = "/io/github/jithendiran/Argussweep/Monitor1", "io.github.jithendiran.Argussweep.Monitor1"
    monitor = bus.get_proxy_object(name, path, await bus.introspect(name, path)).get_interface(name)
    ready = asyncio.Event()
    monitor.on_sampled(lambda number: ready.set())
    await monitor.call_subscribe(1000, ["cpu"])
    for _ in range(5):
        await ready.wait(); ready.clear()
        number, devices = await monitor.call_get_devices(["cpu"])
        for reading, status, value in devices[0][4]:
            if reading == "cpu.usage" and status == 0:
                print(f"{value.value:.1f} %")

asyncio.run(main())
```

A web page cannot use D-Bus itself: let a small local backend do it. Such a backend must listen on this computer only and must not
offer `ControlProcess` without its own sign-in, because it acts with your rights.

C++: link `argussweep_core` and use `Sampler` (`core/sampler.h`) to read without any service.
