# Memory and swap: page and readings

## What it does
The page "Memory" shows how full the memory is, what it is used for, swap, and the installed modules.
Device kinds: `memory`, `swap` (only when the computer has swap), `memory-module`, `memory-slot` (empty), `memory-hardware`
(all modules in one line). The service reads `/proc/meminfo`; the modules come from udev's database, which every user may read.

## Sources
- `core/collectors/memory.cpp`: `MemoryCollector`
- `core/collectors/memory_modules.cpp`: `memoryModules()`, slots and modules
- `core/metrics.def#memory`: the ids of memory
- `core/metrics.def#swap`: the ids of swap
- `app/qml/Hardware.qml#memory`: page and table "Apps using memory"
- `app/qml/Hardware.qml#swap`: table "What is in swap"

## On the page
Topics asked for: `memory`, `sensors` (module temperature), `processes` and `memory-reads`.

| Shown | Reading | Remarks |
|---|---|---|
| Tile "In use" | `memory.used` | the note has `memory.usage` and `memory.total` |
| Tile "Available" | `memory.available` | what programs can still get, file cache included |
| Tile "Swap used" | `swap.used` of `swap` | |
| Tile "Slowed by memory" | `system.pressure.memory` | last 10 seconds, made by Linux |
| Graph "Memory usage over time" | `memory.usage` | one line, axis always to 100 % |
| "Memory distribution" | `memory.apps`, `memory.kernel`, `memory.shared`, `memory.cached`, `memory.unused` of `memory.total` | `ShareBlock`. The five parts add up to all memory. Apps opens the processes page, kernel the kernel page |
| Card "Memory pressure and writeback" | `system.pressure.memory`, `memory.dirty`, `memory.writeback` | |
| Table "Apps using memory" | memory, "Read from RAM", swap | `processes/memory-reads.md` |
| Tab "Swap": tiles | `swap.used`, `swap.in.rate`, `swap.out.rate` | |
| Tab "Swap": graph | `swap.usage` | |
| Tab "Hardware" | `memory-hardware` with "Bandwidth now" and "Bandwidth at most", one `memory-module` chosen by the user, `part-sensor` of type memory | |

## Call stack
```
Sampler::sample -> MemoryCollector::collect(now)
  /proc/meminfo -> memoryField() for each line     kernelMemory() -> the kernel's sum (common.cpp)
  swapRates() -> /proc/vmstat -> vmstatField("pswpin", "pswpout") -> CounterRate::update()
  once: /run/udev/data/+dmi:id -> memoryModules() -> one device for each slot, then the summary; appendBandwidth()
```
`MemoryCollector::rest()` forgets the modules when nobody looks. The way to the screen: `value-path.md`.

## Readings
| Reading | How (names of `/proc/meminfo`) |
|---|---|
| `memory.total`, `memory.available` | MemTotal, MemAvailable |
| `memory.used` | MemTotal - MemAvailable |
| `memory.usage` | used / total |
| `memory.unused` | MemFree |
| `memory.shared` | Shmem: shared memory and RAM drives. Linux counts it as cache, but it cannot be dropped |
| `memory.cached` | Cached - Shmem + Buffers |
| `memory.kernel` | `kernelMemory()`: see `hardware/kernel.md` |
| `memory.apps` | MemTotal - unused - shared - kernel - cached |
| `memory.dirty`, `memory.writeback` | Dirty, Writeback |
| `swap.total`, `swap.used`, `swap.usage` | SwapTotal, SwapTotal - SwapFree, used / total |
| `swap.in.rate`, `swap.out.rate` | pages per second of `pswpin`, `pswpout` x page size |
| `memory.module.size`, `memory.module.type`, `memory.module.speed`, `memory.module.rated_speed` | udev keys SIZE, TYPE, CONFIGURED_SPEED_MTS, SPEED_MTS |
| `memory.module.maker`, `memory.module.part`, `memory.module.form`, `memory.module.detail`, `memory.module.technology` | MANUFACTURER, PART_NUMBER, FORM_FACTOR, TYPE_DETAIL, MEMORY_TECHNOLOGY |
| `memory.slots.used`, `memory.slots.total` | slots without PRESENT=0; what the firmware declares, or what is listed |

| `memory.bandwidth` | channels x 8 bytes x slowest configured speed. Channels: the different `BANK_LOCATOR` with "CHANNEL" that have a module |
| `memory.bandwidth.kind`, `memory.bandwidth.max.kind` | (Internal) the number of channels, "1 channel" or "2 channels" |
| `memory.bandwidth.max` | the same with the rated speed. Both are limits worked out, not data moving |

Lines of the database look like `E:MEMORY_DEVICE_1_TYPE=DDR5`. "Unknown", "Not Specified" and "None" count as not reported.

## Rules
- The five parts must add up to the total. A new part has to be taken out of another one.
- `memory.used` is not the sum of the parts apps + kernel + shared: Linux works out MemAvailable itself.

## If something is wrong
| What you see | Look at |
|---|---|
| Used differs from another program | some count MemTotal - MemFree - Cached |
| Parts missing, total there | one of Shmem, Cached, SReclaimable, SUnreclaim is missing: `memory.apps` then has no value |
| No swap tab values | SwapTotal is 0: there is no device `swap` |
| Swap rates "Measuring…" | first reading |
| No bandwidth | the firmware names no channels, or a module gives no speed |
| No modules | `/run/udev/data/+dmi:id` is missing or has no `MEMORY_DEVICE_` lines (old systemd, virtual machine) |
| Apps of the table do not add up | shared pages count for each program that uses them |

## Tests
`test_collectors`: `memory()`, `memoryPartsAddUp()`, `swapTraffic()`, `memoryFromUdev()`, `memoryBandwidth()`.


Verified: 34c432db9d90
