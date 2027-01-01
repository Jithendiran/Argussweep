# The command line: argussweepctl

## What it does
Shows the same readings as the window, through the same client library. The first tool for a wrong value: if it is right here,
the fault is in the window; if it is wrong here too, it is in the collector.

## Sources
- `cli/main.cpp`: every command that prints and ends, and the start of the live view

## Commands
| Command | Function | Shows |
|---|---|---|
| `devices TOPIC...` | `printDevices()`, with `--raw` `printRawDevices()` | each device with its readings |
| `top` in a terminal | `runLive()` | the live view: `live-view.md` |
| `top` piped | `printTop()`, with `--raw` `printRawProcesses()` | the 20 busiest processes; raw: all, with reads from RAM as "memory" in the last column |
| `process PID` | `printProcess()` | all details |
| `process PID LIST` | `printProcess()` | threads, files, connections, environment or limits; another user's says that only the administrator may |
| `metrics` | `printCatalogue()` | every reading: id, unit, access, name |
| `diagnostics` | `printDiagnostics()` | memory of the service, clients, interval, time for each topic |

`--raw`: exact numbers in base units, tab-separated, for scripts. The fifth column of devices is the status: 0 ok, 1 waiting,
2 needs administrator, 3 not reported, 4 failed. `--private`: also command lines and variables.

What is written for people uses the units chosen in the window (`chosenUnits()`, from `argussweeprc`: `units.md`), also in
the live view, which reads them when it starts. `--raw` never does.

## Call stack
```
main -> argumentFault -> sayWhatIsNotUsed -> Command::start -> DBusSource::want
     -> two readings, 500 ms apart -> the print function -> written -> end
```
`argumentFault()` ends at once on a topic that `devices` does not have, a process number that is not a number and a list
that does not exist: the service would stay silent about the first, and the second would be read as 0. An unknown command
is named before the help. `sayWhatIsNotUsed()` names on standard error the arguments and a `--raw` that do nothing; the
command is still done, as a script may rely on it.

It waits for the second reading, because shares and speeds need two. `top` and `process` count only the answers about
processes: they also ask for `memory-reads`, whose answer arrives for the same reading. A process with no second reading
yet shows `-`. After 10 seconds without an answer it gives up.

## Rules
- Columns of `top` and names of readings are as wide as usual, and wider when the longest needs it: two values never touch.
- In `top` a value that Linux hides is `admin`, graphics too: never 0.
- An empty value is written `-`. A topic with no device says so on standard error, and ends with success.
- What cannot be written, as on a full disk, ends with an error (`written()`).
- It reads nothing from Linux itself. It asks the service, like every other program.
- The commands that print never ask for a password and never call the helper. The live view does both, as the window does.
- The raw columns are used by scripts: add new ones at the end.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| command | `Command::start()` | its name, and the topics it asks for. Exception: `diagnostics`, which `main()` calls itself |
| | its print function | what it writes |
| | the description in `main()` | the help text |
| check of the arguments | `argumentFault()` | the message for a wrong topic, process number or list |
| | `sayWhatIsNotUsed()` | what each command takes |
| option such as `--raw` | `main()`, and the constructor of `Command` | its help; its value |
| the chosen units | `chosenUnits()`, `settingsFile()` | every text for people goes through them |

## If something is wrong
| What you see | Look at |
|---|---|
| "No answer from the monitor service." | `backend/monitor-service.md` |
| "Could not write the output." | the disk or the file it was sent to |
| `top` shows 0 or `-` for every process | it printed after the first reading: what `Command::start()` counts |
| "Measuring…" in an answer | the source needs more than two readings, such as BlueZ on the first question |
| It talks to the wrong copy | the bus name is fixed when it is built: `ARGUSSWEEP_INSTANCE` in `backend/installation.md` |

## Tests
Used by `tests/accuracy.sh`, by hand. `test_bus` runs the program: `topWaitsForTheSecondReading()`,
`topSaysNothingOfHiddenGraphics()`, its columns, names and messages, and a full disk. It sets a UTF-8 locale for what it
starts: without one, as in a bare container, Qt writes a warning into the messages it compares. The library below it has `test_bus` and `test_format`. The live view: `live-view.md`.


Verified: 053410533dbd
