# Numbers as text: units

## What it does
Makes text from numbers, in the units the user chose, and finds the round top value of a graph. The only place that converts:
the service always speaks bytes, bytes per second, hertz, degrees Celsius, seconds, watts and percent.

## Sources
- `client/format.cpp`: all the writing of numbers
- `client/format.h`: `UnitChoices`, `DataUnit`, `Magnitude`, and the functions
- `client/unit_settings.cpp`: the choices as `argussweeprc` keeps them: `readUnitSettings()`, `unitChoices()`
- `client/unit_settings.h`: their order, for the window and the command line
- `app/formatter.h`: hands them to QML as `Session.formatter`

## Call stack
```
a reading:  formatReading(reading, info, choices)
               no value -> words, see below
               shownUnit(info) -> formatNumber(unit, value, choices) -> data -> amount, or temperature, frequency, formatDuration
a graph:    Graph.qml label() -> Formatter::number()      Graph.qml ceiling -> Formatter::ceiling() -> niceCeiling()
a limit:    the list "limits" of a process -> formatLimit(), in the window, the live view and `process PID limits`
```

## Rules of the text
| Status | Text |
|---|---|
| waiting | Measuring… |
| needs administrator | Needs administrator access |
| not supported | Not reported |
| failed | Could not be read |

| Unit | Text |
|---|---|
| percent | one digit after the point below 10, else none |
| bytes, bytes/s | automatic: the largest unit with a number below 1024 or 1000, one digit. A fixed size: up to two digits, "<0.01 GiB" for less |
| bits | never single bits: at least kbit, one digit below 10 kbit, "<0.1 kbit/s" for less |
| bits/s | the speed of a connection as it is sold, in bits. A network connection ("net.") follows the network speed setting when that is in bytes |
| hertz | automatic: MHz below 1 GHz, else GHz with two digits |
| celsius | no digits, in the chosen unit |
| seconds | the two largest parts: "3 d 4 h" |
| not a number | "Not known" |

Which setting applies to bytes is decided by the id, in `shownUnit()`: "net." and "bluetooth." speeds follow the setting for network
speed; amounts of "disk.", "volume.", "net.", "bluetooth." and "process.io." follow drive and file sizes; every other amount is
memory; every other speed is drive speed.

Two texts arrive with sizes already in them: the processor's caches ("6 × 32 KiB") and the limits of a process ("8 MiB").
They stay as written until the user chooses a memory unit or size; `formatLimit()` also groups the numbers of limits.

`niceCeiling()` gives 1, 2 or 5 times a power of ten in the unit on screen, never below 100 K, so that a quiet device does not
fill its graph with a few bytes.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| unit of a reading | `Unit` in `core/metrics.h`, `unitName()` in `core/metrics.cpp` | the unit and its public name |
| | `formatNumber()` in `client/format.cpp` | its text |
| | `docs/API.md` | its name for other programs |
| unit the user can choose | an enum and `UnitChoices` in `client/format.h` | the choices |
| | `Choice` in `app/settings.h`, in the order of `client/unit_settings.h` | its name for QML |
| | `kSettings`, `defaultValue()`, `unitChoices()` in `client/unit_settings.cpp` | its key in the file, its values |
| | `app/qml/SettingsPage.qml` | the control |

## If something is wrong
| What you see | Look at |
|---|---|
| A value in the wrong kind of unit | `shownUnit()`: a new group of ids is not in its list |
| Axis and value have different units | both must come from the same unit name: `unit` of the chart in `Hardware.qml` |
| Changing a unit does nothing | the binding must name `Session.settings.choices`; models get `Settings::changed` |

## Tests
`test_format`: `numbers()`, `dataInEveryUnit()`, `temperatureAndFrequency()`, `readingsFollowTheirArea()`, `roundTopsOfGraphs()`,
`unitsOnTheAxisAreThoseOfTheValue()`, `writtenSizesAndLinkSpeeds()`, `savedUnitChoices()`, `missingValuesAreNeverZero()`;
`test_live`: `theChosenUnitsAreUsed()`; `app_clicks`: `unitsFollowTheSettings()`.


Verified: ba7fc2a4548a
