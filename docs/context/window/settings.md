# Settings

## What it does
Keeps the user's choices in `~/.config/argussweeprc` and applies them at once. There is no "Apply" button. Colours, fonts, icons and
language are not here: they come from the desktop.

## Sources
- `app/settings.cpp`: `Settings`: reads, checks, saves
- `app/settings.h`: the properties and their limits
- `app/qml/SettingsPage.qml`: the page
- `app/qml/SettingsCard.qml`: a card with some settings
- `app/qml/SettingRow.qml`: one setting: name, explanation, control

## The choices
| Shown | Key, group "General" | Values | Used by |
|---|---|---|---|
| Refresh interval | IntervalMs | 500 to 5000 on the page | `Session::applyTopics()` |
| Graph history | HistorySeconds | 10 to 300 seconds, at first 60 | `History`, `Graph.qml` |
| Temperature, network speed, memory, drive sizes, drive speed, clock | Temperature, NetworkSpeedUnit, NetworkSpeedSize, MemoryUnit ... | numbers of the lists in `client/format.h` | `backend/units.md` |
| Count each processor thread as 100% | CpuPerThread | off | `ProcessModel` |
| Show column totals | ColumnTotals | off | `ProcessTable.qml` |
| Lock automatically after; shown while unlocked | LockMinutes | 1 to 10 minutes, at first 3 | `AdminAccess::setLockAfter()` |
| "Group by app" above a table | Grouped | on | `ProcessModel` |
| Sidebar as icons, "Hardware" folded | SidebarCollapsed, HardwareFolded | off | `Sidebar.qml` |

Group "Columns": the columns chosen for each table, by its name. Group "ColumnWidths": widths in pixels by "table/column".
Group "Terminal": the columns and widths of the live view, in characters: `backend/live-view.md`.
A second copy for development has a file of its own: `backend/installation.md`.

## Call stack
```
start:   Settings::Settings reads each key and puts it into its limits -> apply() -> units()
change:  SettingsPage.qml -> a setter -> Settings::store: write, sync, signal
            changed                -> Session::applyTopics; every model shows its texts again
            historySecondsChanged  -> graphs      lockMinutesChanged -> AdminAccess
            sidebarChanged, columnsChanged -> only what they are about
```
In the lists of data units one entry is two settings: `choice` is the way of counting, `choice + 1` the size.

## Rules
- The file is not trusted: a number out of range becomes the nearest allowed one, an unknown choice the first one.
- Names of keys are public: people have files with them. Never rename one.
- Two properties must not share a signal when a binding on one writes to the other: that is a loop. That is why there are five.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| setting | `app/settings.h` | the property, its getter and setter, its limits |
| | `Settings::Settings()` in `app/settings.cpp` | its key in the file and its first value |
| | its setter in `app/settings.cpp` | `store()` with the same key, and the signal that tells the others |
| | a `SettingRow` in `app/qml/SettingsPage.qml` | its name, explanation and control |
| | the part that uses it | reads `Session.settings` in QML, `Session::settings()` in C++ |
| | `tests/test_models.cpp` | `settingsAreSavedAndStayInRange()` |

## If something is wrong
| What you see | Look at |
|---|---|
| A choice is not kept | is the file writable? `Settings::store()` calls `sync()` |
| A choice has no effect until the page is opened again | the binding does not name the setting |
| Temperature in Fahrenheit at first | follows the country set in the desktop: `defaultValue()` in `client/unit_settings.cpp` |

## Tests
`test_models`: `settingsAreSavedAndStayInRange()`, `aDamagedSettingsFile()`, `chosenColumnsAndWidthsAreKept()`; `app_clicks`:
`settingsAreTakenAtOnce()`, `unitsFollowTheSettings()`.


Verified: 59db18a87801
