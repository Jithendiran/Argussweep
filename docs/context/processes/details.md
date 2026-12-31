# Details of one process

## What it does
A click on a process opens a panel at the side: values in groups, and five lists (files, network, threads, limits, variables).
They are read only for the process that is open.

## Sources
- `core/process/handle.cpp`: opens exactly one process; reads `/proc/PID/stat`
- `core/process/handle.h`: `ProcessKey`, `ProcessHandle`, `ProcessStat`
- `core/process/details.cpp`: the single values
- `core/process/details.h`: `readProcessDetails()`
- `core/process/lists.cpp`: the five lists
- `core/process/lists.h`: `ProcessList`, `TextTable`, `readProcessList()`
- `core/metrics.def#process`: the ids
- `app/process_inspector.cpp`: asks for them and puts them in groups
- `app/process_inspector.h`: the class `ProcessInspector`
- `app/qml/ProcessPanel.qml`: the panel

## Call stack
```
click on a row -> ProcessTable.qml -> Main.inspectProcess(process) -> ProcessPanel.show(process)
ProcessInspector::refresh, at once and then every 2 seconds
  as the user:           DBusSource::details / list -> MonitorService::getProcessDetails / getProcessList
  unlocked, and another user's or refused to its owner:
                         AdminAccess::details / list -> HelperService::getProcessDetails / getProcessList
     ProcessHandle::open(proc, key)  -> readProcessDetails(process)  or  readProcessList(process, list)
ProcessInspector::showDetails -> rows with a section -> ProcessPanel.qml
TextTableModel::show          -> rows of a list
```

## Readings
| Ids | From |
|---|---|
| `process.start`, `process.cpu_time`, `process.nice`, `process.faults.minor`, `process.faults.major` | `stat`, by `appendStat()` |
| `process.command` | `cmdline`; private: shown after a click |
| `process.exe`, `process.cwd`, `process.root` | the links exe, cwd, root |
| `process.status.*`, such as `process.status.PPid` | the lines of `status` |
| `process.memory.*` | the lines of `smaps_rollup` |
| `process.io.*` | the lines of `io` |
| `process.wchan`, `process.loginuid`, `process.security_label`, `process.cgroup`, `process.oom_score` | wchan, loginuid, attr/current, cgroup, oom_score |
| `process.open_files` | number of entries in `fd` |

`appendKeyValueFile()` reads the files of "Key: value" lines. The part of the id after the dot is the key of the kernel, so a new
line of the kernel needs only a line in `core/metrics.def`.

| List | Function | From |
|---|---|---|
| threads | `readThreads()` | `task/TID/stat` |
| files | `readFiles()` | links in `fd`; `openedText()` turns "socket:[12]" into "Socket 12" |
| connections | `readConnections()` | `net/tcp`, `tcp6`, `udp`, `udp6`, only the sockets of this process; `socketAddress()` |
| environment | `readEnvironment()` | `environ`: variables given at the start |
| limits | `readLimits()` | `limits` |

At most 2,000 rows; then `cut` is true and the panel says so. EACCES gives "needs administrator", a missing file "not reported".

## On the panel
Groups, by `sectionOf()` and `placeOf()`: At a glance (open), Memory, Drives, Processor time, Identity, Rights and protection
(closed). What the user opened stays open for the next process. Values that are not reported are left out here.
"Variables" can contain passwords: shown only after a click, and hidden again for the next process.

## Rules
- One's own process is asked as the user first. Linux keeps some from their owner, such as a program that holds secrets, or
  this app itself after "Unlock": refused and unlocked, `retryThroughHelper()` asks the helper, from then on for that process.
- Read only through `ProcessHandle::dir()`. It is one open folder: if the number is given to a new process, reading fails.
- `clearSecrets()` runs when the process, the list, the visibility or the lock changes. An answer to an older question is dropped
  (`m_question`). Nothing protected stays in memory after locking.
- `/proc/PID/stat` is read from the last ")": a program may have brackets in its name.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| single value | a line in `core/metrics.def` | id, label, unit |
| | `kKeyValueFiles`, `kTextFiles`, `kLinks` or `appendStat()` in `core/process/details.cpp` | the file it is read from |
| | `kPlaced` in `app/process_inspector.cpp` | its group and place on the panel; without a line the id decides |
| list | `ProcessList` in `core/process/lists.h`, `kListNames` in `core/process/lists.cpp` | the list and its name on D-Bus |
| | `readProcessList()` and its own function in `core/process/lists.cpp` | its columns and rows |
| | `app/qml/ProcessPanel.qml` | its tab |
| | `cli/main.cpp` | its name in the help of argussweepctl |
| | `docs/API.md` | its name for other programs |
| how often the panel reads | `kRefreshMs` in `app/process_inspector.cpp` | 2 seconds |

## If something is wrong
| What you see | Look at |
|---|---|
| "This process has ended" | the answer was "Gone": the number has another start time, or none |
| "Only the administrator may see this" | EACCES. Unlock; if it stays after unlocking, Linux hides it from root too |
| Panel does not update | `ProcessInspector` reads only while `active`, which is the panel's `visible` |
| A value of the kernel is missing | no line for it in `core/metrics.def`, or the kernel is too old |
| A value is in the wrong group | `sectionOf()` in `app/process_inspector.cpp` |

Compare with `argussweepctl process PID`.

## Tests
`test_processes`: `ownProcess()`, `lists()`, `otherUsersProcessNeedsAdmin()`; `test_models`: `protectedDetailsAreLockedAtFirst()`,
`ownProtectedProcessIsAskedThroughTheHelper()`;
`app_clicks`: `searchAndOpenAProcess()`; `test_hostile`: `processes()`.


Verified: 7473da1ee1a5
