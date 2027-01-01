# All processes: the scan

## What it does
Reads every process of the computer again and again, and works out how much each one uses. It feeds the topic `processes`,
which every table of programs shows. The service runs it as the user; the helper runs the same code as root while unlocked.

## Sources
- `core/process/table.cpp`: `ProcessTable`, the scan
- `core/process/table.h`: `ProcessSample`, `ProcessFlag`, `DeviceUse`
- `core/process/app_id.cpp`: which app a process belongs to
- `core/process/app_id.h`: its interface

## Call stack
```
Sampler::sample -> ProcessTable::scan(now)                       helper: HelperService::getProcesses -> ProcessTable::scan
  refreshSockets()        counters of all connections: network-use.md
  settleEnded()           drive use of ended processes, which Linux adds to the one that started them
  for each number in /proc -> readOne()
     parseProcessStat()   /proc/PID/stat
     refreshIdentity()    status, cmdline, cgroup      every 10th scan
     refreshDevices()     status, fd/                  every 5th scan, or when a new connection appeared
     readIo()             /proc/PID/io
     readGraphics()       /proc/PID/fdinfo/N of the graphics files
     addTraffic()         its connections
     readMemoryReads()    counters of the processor, only while the topic `memory-reads` is wanted: memory-reads.md
  forget processes that ended
```
Then: `MonitorService::getProcesses()` -> D-Bus -> `DBusSource::fetch()` -> `Session::refreshProcesses()` -> `ProcessModel::update()`.
The costly steps are spread: a process has its turn when (scan number + PID) divides evenly by 10 or by 5.

## Data
| Field | From | How |
|---|---|---|
| key | `/proc/PID/stat` | number and start time. Another start time: counted from the beginning again |
| name | `stat`, `cmdline` | Linux cuts names at 15 characters; the full one is taken from the command line |
| app | `cgroup` | `appIdFromCgroup()`: "org.kde.dolphin", or "unit:cups.service", or empty |
| user | `status`, line Uid | the effective user, the second number |
| cpuPercent | `stat`, user + system ticks | ticks per second / ticks in a second / processor threads x 100. 100 = the whole processor |
| memoryBytes | `stat`, resident pages | pages x page size, with shared pages |
| swapBytes | `status`, VmSwap | |
| readRate, writeRate, readBytes, writtenBytes | `io`: read_bytes, write_bytes | read: what came from a drive. Written: counted when the program writes; Linux brings it to the drive up to 30 seconds later. The speed leaves out what ended child processes had moved (`DriveCounter`) |
| gpuPercent | `fdinfo`: drm-engine-* | busy nanoseconds per second; the busiest engine counts |
| gpuMemoryBytes | `fdinfo`: drm-resident-* or drm-memory-* | each graphics client once for each card; also in two parts: `hardware/graphics.md` |
| connections, receiveRate, sendRate | the socket list | `network-use.md` |
| uses | open files | per device: "net:NAME", "gpu:cardN", "gpu-memory:cardN", "volume:MAJOR:MINOR", "memory" |

Flags (`ProcessFlag`, same bits in `client/types.h`): 1 kernel thread, 2 speeds not known yet, 4 drive use hidden by Linux,
8 open devices hidden by Linux, 16 camera, 32 graphics, 64 neural processor, 128 network, 256 reads from RAM are counted, 512 Linux does not let the user count them.

## Which app
`cgroupPath()` takes the line that begins with "0::". `appIdFromCgroup()` goes through the path from the inside out and takes the
first unit it knows: `app-LAUNCHER-APPID-RANDOM.scope` and `app-APPID@RANDOM.service` give the app, another `NAME.service` gives
"unit:NAME.service". The name and icon for people come later, in `AppNames`: `table-on-a-page.md`.

## Rules
- Names are never trusted: a program chooses its own name, brackets included.
- Open files are looked at with `statx` and `AT_STATX_DONT_SYNC`, so a dead network drive is never contacted.
- A process that ends during the scan is left out. That is no error.
- "Not allowed" sets a flag. It never becomes 0 without the flag.
- What Linux does not count for each device, such as bytes per drive, is not made up.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| value of a process | `ProcessSample` in `core/process/table.h` | the field |
| | `ProcessTable::readOne()`, or the function of its file in the call stack | how it is read |
| | the D-Bus message | "value of a process" in `backend/messages.md`: it has to match on both sides |
| how often the costly parts are read | `kIdentityRefreshSamples`, `kOpenFilesRefreshSamples` in `core/constants.h` | every 10th and every 5th scan |

## If something is wrong
| What you see | Look at |
|---|---|
| Speeds are missing at first | flag 2: two scans are needed |
| Swap, open files or graphics lag behind | normal: looked at every 5th scan |
| Name or app wrong for some seconds | read every 10th scan, `ProcessTable::refreshIdentity()` |
| Wrong app, or "Other processes" | the control group: `cat /proc/PID/cgroup`, then `appIdFromCgroup()` |
| Drive use says "Locked" | flag 4: another user's process. Unlock, or run as that user |
| No graphics use | the driver writes no `drm-engine-` lines in `/proc/PID/fdinfo` |
| Processor use differs from `top` | there 100 % is one thread; the setting "Count each processor thread as 100%" does the same |
| The drive writes, and no program does | what programs wrote some seconds ago, the notes of the file system itself, or programs of other users |
| A program runs on a drive and shows 0 B/s | Linux had the files in memory already: nothing was read from the drive |
| Slow | `argussweepctl diagnostics`, time of the topic `processes` |

## Tests
`test_processes`: `reusedNumberIsANewProcess()`, `graphicsUse()`, `openFilesPerVolume()`, `totalsSwapAndGraphicsMemory()`,
`endedProcessesAreNotCountedTwice()`, `namesLeaveOutArguments()`; `test_base`: `processNamesCannotBreakStat()`, `appIds()`. By hand: `tests/accuracy.sh`.


Verified: 24d2d274d603
