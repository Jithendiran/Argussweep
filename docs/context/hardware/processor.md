# Processor: page and readings

## What it does
The page "Processor" shows how busy the processor is, its temperature, speed and power, every thread, and what it is.
The backend part reads `/proc/stat` and `/sys`. Device kinds: `cpu` (the whole, id `cpu`) and `cpu-thread` (id `cpu:N`).

## Sources
- `core/collectors/cpu.cpp`: `CpuCollector`, everything except power
- `core/collectors/cpu_times.cpp`: shares of time from two readings of `/proc/stat`
- `core/collectors/cpu_times.h`: `CpuTicks`, `CpuShares`, `shareReading()`
- `core/metrics.def#cpu`: the ids
- `app/qml/Hardware.qml#cpu`: what is on the page, and the table of programs

Package power is read elsewhere: `backend/helper.md`.

## On the page
Topics asked for: `cpu`, `memory`, and `processes` for the table.

| Shown | Reading | Remarks |
|---|---|---|
| Tile "Processor usage" | `cpu.usage` | whole processor, 100 % = all threads busy |
| Tile "Temperature" | `cpu.temperature` | |
| Tile "Current speed" | `cpu.frequency` | the fastest thread, not an average |
| Tile "Slowed by the processor" | `system.pressure.cpu` | last 10 seconds, made by Linux |
| Graph "Processor activity" (percent, zooms) | `cpu.usage` busy overall, `cpu.usage.user` apps, `cpu.usage.kernel` Linux, `cpu.usage.interrupts` devices, `cpu.iowait` waiting for drives | five lines. Interrupts are a part of kernel. Waiting for drives is idle time and not a part of busy |
| Graph "Package power" (watts) | `cpu.power` | needs the installed helper, no password; without it the graph says so |
| Graph "Temperature" | `cpu.temperature` | |
| Card "How processor time is spent" | the four parts of the first graph | |
| Card "System load and delays" | `system.load`, `system.pressure.cpu`, `system.pressure.memory`, `system.pressure.io`, `system.uptime` | rows without a value are left out |
| "Activity by logical processor" | `cpu.usage` of each `cpu-thread` | `ThreadsBlock`, one small graph each |
| Table "What uses the processor" | processes | `processes/table-on-a-page.md` |
| Tab "Hardware" | configuration, properties, limits, cache | the ids below |

## Call stack
```
Sampler::sample -> Sampler::timed -> CpuCollector::collect(now)
  first time only:  readIdentity()  /proc/cpuinfo    readCaches()  /sys/devices/system/cpu/cpuN/cache
  every time:       /proc/stat, each "cpu" line -> parseCpuTicks() -> sharesBetween(before, now) -> shareReading()
                    frequency() cpufreq    temperature() hwmon    pressurePercent() /proc/pressure
                    appendConfiguration()  appendHardware()
```
The way from there to the screen is the same for every value: `value-path.md`.
Power: `Session::refreshHardware()` -> `AdminAccess::hardware()` -> helper `PrivilegedHardware::read()` -> `Session::mergeDevices()`
puts it in the place of the reading "needs administrator"; `History::recordPackagePower()` draws it.

## Readings
Shares come from the difference of two readings. `total` is the sum of the eight columns user, nice, system, idle, iowait, irq,
softirq, steal. A column that went back counts as 0.

| Reading | From | How |
|---|---|---|
| `cpu.usage` | `/proc/stat` | (total - idle - iowait) / total |
| `cpu.usage.user` | `/proc/stat` | (user + nice) / total |
| `cpu.usage.kernel` | `/proc/stat` | (system + irq + softirq) / total |
| `cpu.usage.interrupts` | `/proc/stat` | (irq + softirq) / total |
| `cpu.iowait` | `/proc/stat` | iowait / total |
| `cpu.frequency` | `cpufreq/scaling_cur_freq` | kHz x 1000; whole processor: highest of all threads |
| `cpu.frequency.max`, `cpu.frequency.min` | `cpufreq/cpuinfo_max_freq`, `cpuinfo_min_freq` | highest of all threads; first thread |
| `cpu.frequency.limit.low`, `cpu.frequency.limit.high` | `scaling_min_freq`, `scaling_max_freq` | first thread |
| `cpu.frequency.driver`, `cpu.governor`, `cpu.energy_preference` | `cpufreq/` | text, first thread |
| `cpu.boost` | `cpufreq/boost`, else `intel_pstate/no_turbo` turned round | "On" or "Off" |
| `cpu.temperature` | hwmon chip named k10temp, zenpower, coretemp or cpu_thermal: the list `kDrivers` in `CpuCollector::temperature()` | `temp1_input` / 1000 |
| `cpu.power` | powercap, by the helper | always "needs administrator" from this file |
| `cpu.cores`, `cpu.sockets` | `/proc/cpuinfo` | different pairs of "physical id" and "core id"; different "physical id" |
| `cpu.threads` | `/proc/stat` | number of `cpuN` lines |
| `cpu.vendor`, `cpu.family`, `cpu.model`, `cpu.stepping`, `cpu.microcode` | `/proc/cpuinfo` | first processor thread |
| `cpu.architecture` | `/proc/sys/kernel/arch` | |
| `cpu.virtualization` | flags of `/proc/cpuinfo` | svm = AMD-V, vmx = Intel VT-x, else "None" |
| `cpu.cache.l1d`, `cpu.cache.l1i`, `cpu.cache.l2`, `cpu.cache.l3` | `cache/indexN` | each cache once, however many threads share it: "6 x 32 KiB" |
| `system.load` | `/proc/loadavg` | the three averages as text |
| `system.uptime` | `/proc/uptime` | first number |
| `system.pressure.cpu`, `system.pressure.memory`, `system.pressure.io` | `/proc/pressure/*` | `avg10` of the first line ("some") |

## Rules
- `cpu.power` is never read here: root alone may read it.
- Every new share must come from `sharesBetween()`, or it will not add up with the others.

## If something is wrong
| What you see | Look at |
|---|---|
| "Measuring…" for the shares | normal for the first reading, and after a gap over 15 seconds (`kMaxRateGapSeconds`): two readings are needed |
| Usage differs from another program | that program may count iowait as busy, or 100 % for each thread |
| No temperature | the chip's name is not in the list in `CpuCollector::temperature()` |
| Speed or governor "Not reported" | no `cpufreq` folder, usual in virtual machines |
| Power "Could not be read" or "Not reported" | helper not installed; or no `package-*` zone in `/sys/class/powercap`: `backend/helper.md` |
| Wrong number of cores | `CpuCollector::readIdentity()`; some machines have no "core id" line |
| Graph empty, tile filled | `window/graphs.md` |

Compare with `argussweepctl --raw devices cpu`.

## Tests
`test_collectors`: `processor()`, `howTheProcessorIsSetUp()`, `processorCaches()`, `packagePower()`. By hand: `tests/accuracy.sh`.


Verified: 613bcc6418fb
