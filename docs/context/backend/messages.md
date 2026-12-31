# Bus layer: owners, event loop, message layout, log

## What it does
Thin C++ around systemd's sd-bus and sd-event, shared by the service and the helper: owners that free things, errors, the event
loop, the end of an unused daemon, watching clients, the layout of messages, and the log.

## Sources
- `bus/bus.cpp`: errors, `guarded()`, event loop, `IdleTimer`
- `bus/bus.h`: owners such as `BusPtr`, `MessagePtr`, `SlotPtr`
- `bus/wire.cpp`: writes readings, devices, processes and tables into messages
- `bus/wire.h`: signatures and `kApiVersion`
- `bus/client_watch.cpp`: `ClientWatch`, tells when a client is gone
- `bus/client_watch.h`: its interface
- `bus/log.cpp`: one line for each event
- `bus/log.h`: its interface

## Functions
| Function | What it does |
|---|---|
| `check()` | throws `BusError` for a negative result of sd-bus |
| `guarded()` | runs a handler; an exception becomes an error reply, because sd-bus is C code |
| `replyError()` | error names: `ProcessGone`, `NeedsAdmin`, `Refused`, `InvalidArgument`, `Failed` |
| `IdleTimer::touch()`, `IdleTimer::hold()`, `IdleTimer::endSoon()` | start the time again; stop it while in use; end in 2 seconds |
| `makeEventLoop()`, `runEventLoop()` | loop that ends at SIGTERM; takes the bus name last, when everything is ready |
| `ClientWatch::add()` | watches the sender of a call. Asks the bus afterwards if it still exists: it may have ended before |
| `ClientWatch::nameLost()` | the client is gone, also after a crash |
| `wire::append()` | one version each for readings, devices, processes, tables |
| `wire::readKey()` | process number and start time; a number above 4,194,304 becomes 0 and is refused |

## Layout
| Thing | D-Bus type | Order |
|---|---|---|
| reading | `(syv)` | id, status, number (`d`) or text (`s`) |
| device | `(ssssa(syv))` | id, kind, parent, name, readings |
| process | `(utuusssuidtddduttttudda(sddu))` | pid, start, parent, user, name, app, state, threads, nice, cpu %, memory, read/s, write/s, gpu %, flags, swap, read, written, gpu memory, connections, receive/s, send/s, uses |
| use of a device | `(sddu)` | device, first, second, count |
| table | `as aas b` | columns, rows, cut |

The other side: `client/types.cpp` (`backend/client-source.md`).

## Rules
- The layout is public. A change here needs `client/types.cpp`, `client/types.h` and `docs/API.md`, and only additions are allowed.
- No personal data in the log: no command lines, no file names.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| value of a process | `ProcessSample` in `core/process/table.h` | the value, filled by `ProcessTable` |
| | `ARGUSSWEEP_PROCESS_FIELDS` in `bus/wire.h`, `wire::append()` in `bus/wire.cpp` | its type and its place in the message |
| | `Process` and `kSignature` in `client/types.h`, and the reading of a `Process` in `client/types.cpp` | the other side: the same types in the same order |
| | `docs/API.md` | its description |
| | `app/process_model.cpp` | how it is shown: `processes/table-on-a-page.md` |
| flag of a process | `ProcessFlag` in `core/process/table.h` and in `client/types.h` | the same bits, once for each side |
| error name | `errorName()` in `bus/bus.cpp`, `errorFrom()` in `client/dbus_calls.h` | the name on the bus; what the client makes of it |

## If something is wrong
| What you see | Look at |
|---|---|
| Client gets nothing, no error | the signature here and `kSignature` in `client/types.h` differ |
| Daemon ends too early | who calls `IdleTimer::hold()`; the helper only uses `IdleTimer::touch()` |
| "take the bus name" in the log | another copy is running |

## Tests
`test_bus`: all; `test_hostile`: `wrongReplies()`.


Verified: 9bf7661f0db2
