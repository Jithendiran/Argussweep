# The command line: argussweepctl

## What it does
Shows the same readings as the window, through the same client library. The first tool for a wrong value: if it is right here,
the fault is in the window; if it is wrong here too, it is in the collector.

## Sources
- `cli/main.cpp`: all of it

## Commands
| Command | Function | Shows |
|---|---|---|
| `devices TOPIC...` | `printDevices()`, with `--raw` `printRawDevices()` | each device with its readings |
| `top` | `printTop()`, with `--raw` `printRawProcesses()` | the 20 busiest processes; raw: all, with reads from RAM as "memory" in the last column |
| `process PID` | `printProcess()` | all details |
| `process PID LIST` | `printProcess()` | threads, files, connections, environment or limits |
| `metrics` | `printCatalogue()` | every reading: id, unit, access, name |
| `diagnostics` | `printDiagnostics()` | memory of the service, clients, interval, time for each topic |

`--raw`: exact numbers in base units, tab-separated, for scripts. The fifth column of devices is the status: 0 ok, 1 waiting,
2 needs administrator, 3 not reported, 4 failed. `--private`: also command lines and variables.

## Call stack
```
main -> argumentFault -> Command::start -> DBusSource::want -> two readings, 500 ms apart -> the print function -> end
```
`argumentFault()` ends at once on a topic that `devices` does not have and on a process number that is not a number:
the service would stay silent about the first, and the second would be read as 0.

It waits for the second reading, because shares and speeds need two. After 10 seconds without an answer it gives up.

## Rules
- It reads nothing from Linux itself. It asks the service, like every other program.
- It never asks for a password and never calls the helper.
- The raw columns are used by scripts: add new ones at the end.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| command | `Command::start()` | its name, and the topics it asks for. Exception: `diagnostics`, which `main()` calls itself |
| | its print function | what it writes |
| | the description in `main()` | the help text |
| check of the arguments | `argumentFault()` | the message for a wrong topic or process number |
| option such as `--raw` | `main()`, and the constructor of `Command` | its help; its value |

## If something is wrong
| What you see | Look at |
|---|---|
| "No answer from the monitor service." | `backend/monitor-service.md` |
| "Measuring…" in an answer | the source needs more than two readings, such as BlueZ on the first question |
| It talks to the wrong copy | the bus name is fixed when it is built: `ARGUSSWEEP_INSTANCE` in `backend/installation.md` |

## Tests
Used by `tests/accuracy.sh`, by hand. No automatic test of its own; the library below it has `test_bus` and `test_format`.


Verified: d1a2fadb6d9b
