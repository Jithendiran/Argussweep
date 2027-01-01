# The table of programs

## What it does
One table for all pages: filtered, grouped by app, sorted, with columns the user chooses. The page "Apps and processes" is this
table; hardware pages show a short one with the programs that use that part; the overview shows the first five.

## Sources
- `app/process_model.cpp`: which rows, in which order, with which texts
- `app/process_model.h`: `ProcessModel`, `ProcessRow`
- `app/app_names.cpp`: the icon of an app
- `app/app_names.h`: `AppNames`
- `client/app_group.cpp`: which app a process is shown under and its name, name of a user; also for the live view
- `client/app_group.h`: `AppGroups`, `userName()`
- `app/qml/ProcessTable.qml`: draws the table: columns, widths, last line with totals
- `app/qml/ProcessRow.qml`: one row
- `app/qml/ProcessesPage.qml`: the page "Apps and processes", its filters
- `app/qml/ProgramsBlock.qml`: the short table on a hardware page
- `app/qml/TopApps.qml`: the first five on the overview
- `app/qml/TableTools.qml`: buttons for the filter, grouping and columns, and the search field
- `app/qml/LeftOut.qml`: says how many programs Linux hides
- `app/qml/ColumnHeader.qml`: a heading that sorts
- `app/qml/PageSearch.qml`: a search field; typing anywhere goes to it

## Call stack
```
Session::processesChanged -> ProcessModel::update()
  findMediaUsers()  who plays or records, from the devices of the topic "media"
  idsOfDevice()     the chosen device; a drive also stands for its volumes
  for each process:  onDevice()  its figures for this device only, or it is left out
                     AppNames::find(app) -> AppGroups::find() -> lookUp() in the menu entries (KService)
                     matches(filter, search)
  grouping, sums for each app -> order() -> nestByParent() -> limit
  SyncedListModel::sync()  only what is different reaches the view: window/models.md
  addTotals()              the last line
ProcessTable.qml -> ProcessRow.qml asks data() for the columns it shows -> columnText()
```

Two menu entries with the same name and command, as Google Chrome ships, are one app: `AppGroups::lookUp()` takes the
shown one for both ids (`mainEntry()`).

## What a page chooses
| Property | Means |
|---|---|
| `show` | Everything, Mine, WithApps, KernelThreads, UsesSwap, UsesDrives, UsesNetwork, UsesGraphics, UsesNpu, UsesMedia |
| `device` | only processes using this device. Network and graphics figures are then for it alone; for a drive the files on it |
| `search` | part of a name, an app, a number or a user |
| `grouped` | from the settings: one row for each app |
| `limit` | the first rows only; it counts apps, not the processes below an open app |
| `holdOrder` | rows keep their places while the pointer is on the table or a menu is open |

`Hardware.tables` in `app/qml/Hardware.qml` says for each part which filter, columns and order `ProgramsBlock` uses. It shows 8
rows, all after a click or while searching. A table shows the figures of its part only, such as graphics share and
graphics memory, never another part's; the user can add the few in `extra`. Bandwidth per program exists for
drives (all of them together), for TCP of a network adapter, and for RAM (`memory-reads.md`). Graphics drivers, the neural
processor, Bluetooth and USB have none, so their tables do not show one.

## Columns
`ProcessTable.qml` has the list (`definitions`): name, title, how it sorts, and what the pointer says on its heading (`help`).
On a graphics table the three memory columns are "Reserved", "Shared" and "Total". A dash in the first two: parts not known. `shown` is what the user chose, else as many as fit
at their narrowest: a dragged width never takes a column away, the table scrolls to the side. The list is made from the
text `shownNames`, so that it is new only when the columns change: a new list rebuilds the headings, which takes a line
away from under the pointer while it is dragged.
Widths can be dragged and are saved; a double click gives the width back. The line at the right of a heading changes that
column (`ColumnHandle`), the name too. The first drag also keeps the width of the names, so that the line stays where it is
left; without one they take what the columns leave. Both are kept for each table: `window/settings.md`.
In a narrow table the names get less (`nameWidth`), so that the first column is in sight, and `TableTools.qml` gives the
search field a line of its own.

On "Apps and processes" the page scrolls when the window is too low for a useful table (`leastHeight`: `window/frame.md`).

Until the first list has arrived (`Session.processesKnown`) a table says that it is loading, not that it is empty.

A cell says "Locked" where Linux hides the value, and "—" where there is none.
State, priority and ID belong to one process: an app shows them while it has only one (`ProcessRow::members`). It is marked
paused when any of its processes is, so that its menu offers "Continue", and shows "—" for shares and speeds while all of them
wait for their second reading. `stateWord()` names a state, also on the panel (`details.md`).
The last line (`addTotals()`): processor, drives, network, open files and threads are added up from the rows. Memory and swap show what
the whole computer uses ("All 12 GiB"), and graphics what the whole card does, because programs share memory. With one graphics
device (or a table for one) the last line also says "All" of its graphics memory: reserved, shared, and both. With two cards and no
device chosen, neither is said. `graphicsDevice()` picks the card.

## Rules
- Three collections have no single program behind them: "Background services", "Other processes", "Linux kernel". Their `keysOf()` is
  empty, so there are no actions on them.
- The kernel's row has the memory of `memory.kernel`: kernel threads have none of their own.
- Never reset the model. Never give QML an array made from readings.
- `ProcessMenu` takes the keys when it opens: the row under it may change.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| column | `Role` in `app/process_model.h` | the name of its value |
| | `data()`, `columnText()` in `app/process_model.cpp` | its value; its text with a unit |
| | `roleNames()` in `app/process_model.cpp` | its name for QML |
| | `Column` in `app/process_model.h`, `compare()` in `app/process_model.cpp` | how the table is sorted by it |
| | `definitions` in `app/qml/ProcessTable.qml` | its title and its explanation |
| | `available` in `app/qml/ProcessesPage.qml`; `columns` and `extra` in `Hardware.tables` | on which table it can be chosen |
| | `addTotals()` in `app/process_model.cpp` | its sum in the last line, if it can be added up |
| filter | `Show` in `app/process_model.h`, `matches()` in `app/process_model.cpp` | its name; which programs it lets through |
| | the list in `app/qml/ProcessesPage.qml`, `show` in `Hardware.tables` | where it can be chosen, or is fixed |
The value itself comes from the service: "value of a process" in `backend/messages.md`.

## If something is wrong
| What you see | Look at |
|---|---|
| Wrong name or icon of an app | `AppGroups::lookUp()`: no menu entry with this id. The id itself: `processes/all-processes.md` |
| A program is missing on a hardware page | `onDevice()`; hidden by Linux: `LeftOut.qml` says how many |
| Rows do not move although values change | `holdOrder`: the pointer is on the table |
| A column is missing | too narrow, or chosen by the user: button "Columns", see `Settings::resetColumns()` |
| An app is in two rows | two app ids whose menu entries differ in name or command, or one has no entry; see the control groups |
| Memory of an app looks too high | the sum of its processes counts shared pages more than once |

## Tests
`test_models`: `groups()`, `sortingAndHolding()`, `onlyTheUsersOfOnePart()`, `onlyTheProgramsOfOneDevice()`, `theLimitCountsApps()`,
`twoEntriesOfOneProgramAreOneApp()`, `anAppOfOneProcessShowsWhatItsProcessDoes()`, `randomChanges()`, `totalsOfATable()`, `chosenColumnsAndWidthsAreKept()`, `theKernelHasMemoryAsAGroup()`, `whatProgramsReadFromMemory()`, `graphicsMemoryInItsTwoParts()`;
`app_clicks`: `theFilterSaysWhatIsShown()`, `columnsAreChosenAndResized()`, `everyLineOfTheStartingColumnsCanBeDragged()`,
`aHardwareTableFiltersAndGroups()`.


Verified: 49d4757ea174
