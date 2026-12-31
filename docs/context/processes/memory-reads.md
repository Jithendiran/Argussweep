# Read from RAM: how fast each process fetches data from memory

## What it does
The column "Read from RAM" on the page "Memory". Linux keeps no such figure. The processor counts it: each time a program needs
data that is in none of its caches, one line of 64 bytes is fetched from the memory modules.

## Sources
- `core/process/memory_reads.cpp`: which events a processor has, the counters of one process
- `core/process/memory_reads.h`: `MemoryEvents`, `MemoryReads`

## Call stack
```
page "Memory": topics "processes" and "memory-reads" -> Sampler::sample -> ProcessTable::countMemoryReads(true)
  memoryEvents(/proc/cpuinfo)   which events to count; nothing for a processor that is not known
  allowManyFiles()              one open file for each counter
ProcessTable::readOne -> ProcessTable::readMemoryReads
  first time: MemoryReads::open()  perf_event_open for each thread, two events
  every scan: MemoryReads::bytes() -> CounterRate -> bytes per second -> `uses`, entry "memory" -> client: Process::memoryRead
other page, hidden window: ProcessTable::countMemoryReads(false) closes all counters
unlocked: HelperService::getProcessesWithMemoryReads, the same code as root, so also for programs of other users
```

## Rules
- Only AMD Zen 4 is known. Another processor shows "—". To add one: its events in `memoryEvents()`, and only after
  `memoryReadsAreExact()` passes on it. A guess would be a false number.
- Reading only. What a program writes leaves the caches later, and the processor does not say whose it was. Writing to memory
  that is in no cache reads it first, and that is counted.
- No total for all of RAM, read or written, and so none for the graphics. The memory controller's counters (`amd_umc_*`, event 0x0a) were
  tried on an AMD Zen 4 processor: exact while 8.59 GB were moved in less than a second (8.63 written), but in ordinary use they fell back
  to 0 again and again: 0.00 GB/s while the cores read 0.12, once -19.68. Probably memory saving power clears them. Do not show them.
- Only what the program does itself, not what Linux does for it: a user may not count that.
- A thread belongs to the counters of the thread that started it, so new threads are never opened again.
- "Locked": another user's program. Unlock.
- `/proc/sys/kernel/perf_event_paranoid` above 2 (Debian and Ubuntu as they come): nothing is counted, "—" everywhere. Linux then
  wants CAP_SYS_ADMIN, which the helper must not get: it allows nearly everything. The owner can set 2, the normal value of Linux.

## If something is wrong
| What you see | Look at |
|---|---|
| "—" for every program | `perf_event_paranoid` above 2, the processor is not in `memoryEvents()`, or a virtual machine without counters |
| "—" for some programs | no room for more open files: `allowManyFiles()` |
| Too low with another profiler running | the counters take turns; what was missed is worked out |

## Tests
`test_processes`: `memoryReadsAreExact()` compares with a known amount, `processorsWhoseCountersAreKnown()`; `test_models`:
`whatProgramsReadFromMemory()`. The helper's rights: `tests/unlock-vm.sh`.


Verified: cf4685c550ac
