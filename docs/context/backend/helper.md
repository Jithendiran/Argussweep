# The helper: argussweep-helper, the only part that is root

## What it does
Reads what Linux shows to root only, and changes processes of other users. D-Bus starts it on the system bus when it is called.
Each call is checked by polkit. It writes no file, has no network, starts no program and ends after 150 seconds without a call, or
2 seconds after its last client has left.

## Sources
- `helper/main.cpp`: start
- `helper/helper_service.cpp`: the eight calls
- `helper/helper_service.h`: the class `HelperService`
- `helper/authorizer.h`: the interface "may this caller do this?"
- `helper/polkit_authorizer.cpp`: the real one
- `helper/polkit_authorizer.h`: the class `PolkitAuthorizer`
- `core/collectors/privileged.cpp`: processor power, and the kernel's records
- `core/collectors/privileged.h`: its interface

## Calls
| Call | Permission | Function |
|---|---|---|
| `Unlock` | `.read`, password | `HelperService::unlock()`: does nothing, the question is the point |
| `GetProcessDetails`, `GetProcessList`, `GetProcesses` | `.read` | the same code as in the service, but root sees all |
| `ControlProcess` | `.control`, a password of its own | `HelperService::control()`: written to the journal |
| `GetProcessesWithMemoryReads` | `.read` | the same, and starts the counters of `core/process/memory_reads.cpp`. `getHardware()` lets them go 10 seconds after the last such call |
| `GetHardware` | `.hardware`, none, only at the computer | `HelperService::getHardware()` -> `PrivilegedHardware::read()` |
| `GetKernelMemory` | `.read`, password | `HelperService::getKernelMemory()` -> `largestKernelCaches()` |

## Call stack
```
HelperService::handle -> guarded() -> ClientWatch::add()
  -> Authorizer::ask, really PolkitAuthorizer::ask -> polkit CheckAuthorization, does not wait
PolkitAuthorizer::answered -> verdict -> HelperService::answer
  Allowed -> the function        Denied -> NeedsAdmin        Cancelled, Failed -> errors of that name
```
A password window opens only when the caller allowed it in the message (`Window::MayAsk` in the client).

## Readings
| Reading | From | How |
|---|---|---|
| `cpu.power` | `/sys/class/powercap/*/energy_uj`, zones named `package-*` | microjoules per second / 1,000,000. Read at most once a second (CVE-2020-8694) |
| `kernel.cache.size`, `kernel.cache.count` | `/proc/slabinfo` | the 12 largest. Read at most every 2 seconds. Names in words by `cacheMeaning()` |

## Rules
- No call may take a path or a command. No call may write a file or start a program.
- `.read` never includes `.control`. The other way round it does.
- Behind `.hardware` only the processor's power: every program of the logged-in user gets it. The kinds of the kernel's memory
  are behind `.read`: a password, like the processes.
- Only a clear "yes" of polkit is a yes. At most 16 questions are open at a time.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| call | `kInterface` in `helper/helper_service.cpp` | its name, its types, its function and the permission it needs |
| | the function in `helper/helper_service.cpp`, declared in `helper/helper_service.h` | what it does |
| | `client/admin_access.cpp` | the caller, and whether a password window may appear |
| | `docs/API.md` | its description |
| permission | `data/helper.policy.in` | who gets it, and whether with a password |
| | `cmake/product.h.in` | its name for C++: `kActionRead`, `kActionControl`, `kActionHardware` |
| time without a call until it ends | `kIdleSeconds` in `helper/main.cpp` | 150 seconds: longer than a password window may stay open |
| time to type the password | `kPasswordTimeoutMs` in `client/admin_access.cpp` | 120 seconds: how long the window waits |
| | `kAnswerMicroseconds` in `helper/polkit_authorizer.cpp` | 115 seconds: how long the helper waits, a little less |
| right of root it has | `data/helper.service.in`, and "Security" in `docs/ARCHITECTURE.md` | the right; the reason for it |

## If something is wrong
| What you see | Look at |
|---|---|
| "Unlock" says the helper is missing | not installed. polkit reads its actions only from `/usr/share`, so a build folder is not enough |
| No processor power | no zone `package-*` (many virtual machines), or first reading |
| Permission refused over remote login | `.hardware` is for the active person at the computer |
| Who ended a process | `journalctl -u argussweep-helper` |
| Works by hand, not installed | rights in `data/helper.service.in` |

## Tests
`test_bus`: `administrator()`, `withoutHelper()`, with a stand-in for polkit; `test_collectors`: `packagePower()`, `kernelCaches()`.
Real permissions: `tests/unlock-vm.sh`, in a virtual machine, never on a computer in use.


Verified: a9daf501b234
