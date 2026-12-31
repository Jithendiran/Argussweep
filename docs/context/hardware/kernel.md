# Linux kernel: page and readings

## What it does
The page "Linux kernel" shows the processor time and memory that belong to no program, which devices interrupt the processor,
the loaded modules, and how this Linux was built, started and protected. Three readers feed it:

| Reader | Topic | Device kinds |
|---|---|---|
| `KernelCollector` in the service | `kernel` | `kernel`, `kernel-interrupt` |
| `SystemCollector` in the service | `system` | `linux`, `kernel-module` |
| `largestKernelCaches()` in the helper | none, asked for by `Session` only while unlocked | `kernel-cache` |

## Sources
- `core/collectors/kernel.cpp`: time, memory, events
- `core/collectors/interrupts.cpp`: `InterruptSources`, the 12 busiest sources
- `core/collectors/interrupts.h`: its interface
- `core/collectors/system.cpp`: version, options, protection, modules
- `core/metrics.def#kernel`: ids of activity and memory
- `core/metrics.def#linux`: ids of the system tab
- `core/metrics.def#module`: ids of modules
- `app/qml/Hardware.qml#kernel`: page and table "Busiest kernel threads"

The sum of the kernel's memory is made by `kernelMemory()` in `core/collectors/common.cpp`, for this page and for Memory.

## On the page
Topics asked for: `kernel`, `cpu`, `memory`, `system`, and `processes`.

| Shown | Reading | Remarks |
|---|---|---|
| Tiles | `kernel.usage`, `kernel.memory` (note `kernel.memory.share`), `kernel.interrupts`, `kernel.switches` | |
| Graph "What Linux itself uses" (percent, zooms) | `kernel.usage` and `kernel.memory.share` | two lines |
| Card "Kernel activity counters" | `kernel.usage.programs`, `kernel.usage.devices`, `kernel.interrupts`, `kernel.switches`, `kernel.starts`, `kernel.files`, `kernel.faults`, `kernel.faults.major` | |
| Table "Interrupt sources" (closed at first) | `kernel.interrupt.thread`, `kernel.interrupt.rate`, `kernel.interrupt.share` | |
| Table "Busiest kernel threads" | processes with the flag kernel thread | view only |
| Tab "Memory": "Kernel memory" | six parts of `kernel.memory` | `ShareBlock` |
| Tab "Memory": "Short of memory" | `kernel.stalls`, `kernel.oom_kills`, `swap.in.rate`, `swap.out.rate` | |
| Tab "Memory": "What the kernel keeps in memory" | `kernel.cache.count`, `kernel.cache.size` | from the helper, after unlocking; while locked the table says so |
| Tab "Modules" | `module.needed_by`, `module.users`, `module.size` | |
| Tab "System" | device `linux`, by section | |

## Call stack
```
Sampler::sample -> KernelCollector::collect(now)
  readActivity()      /proc/stat -> parseCpuTicks(), sharesBetween(); "intr", "ctxt", "processes" -> CounterRate::update()
  readMemory()        /proc/meminfo -> kernelMemory(), percentOf()
  readMemoryEvents()  /proc/vmstat -> vmstatField()
  InterruptSources::update()  /proc/interrupts
Sampler::sample -> SystemCollector::collect() -> readings(), appendModules()  /proc/modules
Session::refreshHardware, only while unlocked -> AdminAccess::kernelMemory -> background(): helper, call GetKernelMemory -> largestKernelCaches()  /proc/slabinfo
```

## Readings
| Reading | How |
|---|---|
| `kernel.usage` | system + interrupts, share of all time in `/proc/stat` |
| `kernel.usage.programs`, `kernel.usage.devices` | system alone; irq + softirq |
| `kernel.interrupts`, `kernel.switches`, `kernel.starts` | per second, from `intr`, `ctxt`, `processes` |
| `kernel.memory.freeable`, `kernel.memory.objects` | SReclaimable, SUnreclaim |
| `kernel.memory.drivers` | VmallocUsed - KernelStack (the stacks are inside VmallocUsed: counted once) |
| `kernel.memory.pagetables` | PageTables + SecPageTables |
| `kernel.memory.stacks`, `kernel.memory.percpu` | KernelStack, Percpu |
| `kernel.memory`, `kernel.memory.share` | sum of the six; share of MemTotal |
| `kernel.files`, `kernel.modules` | first number of `/proc/sys/fs/file-nr`; lines of `/proc/modules` |
| `kernel.faults`, `kernel.faults.major` | per second, `pgfault`, `pgmajfault` |
| `kernel.stalls`, `kernel.oom_kills` | since the start: sum of all `allocstall*` lines; `oom_kill` |
| `kernel.interrupt.rate`, `kernel.interrupt.share`, `kernel.interrupt.thread` | difference of each line of `/proc/interrupts`; share of all; thread with the most |
| `kernel.cache.size`, `kernel.cache.count` | active slabs x pages x page size; active objects. The 12 largest |
| `module.size`, `module.users`, `module.needed_by` | columns 2, 3 and 4 of `/proc/modules` |
| `linux.release`, `linux.build`, `linux.preemption` | `/proc/sys/kernel/osrelease`, `version`; the PREEMPT word in it, by `preemption()` |
| `linux.clock`, `linux.scheduler`, `linux.hugepages`, `linux.swappiness` | clocksource, `sched_ext/root/ops`, transparent_hugepage, `vm/swappiness` |
| `linux.options` | `/proc/cmdline` by `startOptions()`: root, resume, luks and the like become "…" |
| `linux.protection`, `linux.lockdown`, `linux.log_limit` | `/sys/kernel/security/lsm`, `lockdown`, `dmesg_restrict` |
| `linux.taint` | bits of `/proc/sys/kernel/tainted`, in words by `taintText()` |
| `linux.threads_max`, `linux.pid_max` | `/proc/sys/kernel/` |

## Rules
- `startOptions()` hides everything that tells one computer from another. A new option with an id in it belongs there.
- The names of kernel records are translated in `cacheMeaning()` (`core/collectors/privileged.cpp`): longer names first.

## If something is wrong
| What you see | Look at |
|---|---|
| Table of kernel records empty | helper not installed, or `/proc/slabinfo` unreadable: `backend/helper.md` |
| Interrupt table empty at first | two readings are needed; `KernelCollector::rest()` forgets the counters when nobody looks |
| Interrupt has a number for a name | `sourceName()` in `core/collectors/interrupts.cpp` |
| Usage differs from the Processor page | it must not: both use `CpuShares::kernel()` |

## Tests
`test_collectors`: `linuxItself()`, `interruptSources()`, `whichLinuxThisIs()`, `kernelCaches()`.


Verified: e544600ae578
