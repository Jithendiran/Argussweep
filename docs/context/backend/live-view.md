# The live view: argussweepctl top

## What it does
The pages of the window, drawn in a terminal and read again every 2 seconds: a sidebar of pages, graphs, the apps and processes
with their details at the side, and actions on them. `argussweepctl top` opens it when the input and the output are a terminal;
piped, or with `--raw`, `top` prints once: `command-line.md`. It ends with `q` or Ctrl+C, and the terminal is as before.

## Sources
- `cli/live.h`: `LiveView`, and the keys it understands
- `cli/live.cpp`: what is read, what keys do, actions on processes
- `cli/draw.cpp`: what every page looks like
- `cli/pages.h`: what a page is described by
- `cli/pages.cpp`: every page: its kinds of devices, graphs, tables and topics
- `cli/rows.h`: one row of the table of apps, its columns, the kept layout
- `cli/rows.cpp`: the list of columns; filter, grouping, sums and order of that table
- `cli/canvas.h`: lines of coloured text, and the shapes
- `cli/canvas.cpp`: widths, bars, graphs, boxes
- `cli/terminal.h`: the terminal
- `cli/terminal.cpp`: its own screen, keys, signals

## Call stack
```
main -> runLive -> readLayout -> LiveView::setTableLayout
                -> LiveView::start -> applyTopics -> DBusSource::want
Sampled -> DBusSource -> LiveView::takeDevices    mergeDevices(), history of the graphs
                      -> LiveView::takeProcesses  history of each app and process, helper, details, open list
        -> signal changed -> LiveView::frame -> header, sidebar, body, footer -> Terminal::draw
Terminal::readInput -> readKeys -> LiveView::press
Ctrl+Z, a new size, Ctrl+C -> noteSignal -> a pipe -> Terminal::readSignal
a column or width changed -> LiveView::columnsKey -> signal layoutChanged -> writeLayout (main.cpp)
```

## Rules
- `LiveView` knows nothing of the terminal: it gets keys and a size, and gives lines. `test_live` reads them.
- Every line is exactly as wide as the screen. Wrapping is off, so a wrong width is cut and does not move the page.
- Every text goes through `Line::add()`, which replaces control characters and changes of direction. Names of programs,
  files and devices are chosen by others: never write one to the terminal another way.
- A value that is not known is `-`, and one that Linux does not show is `locked`. Never 0: also the graphics of a process
  whose open devices are hidden.
- State, priority and ID belong to one process: an app shows them, and takes a priority, while it has only one.
- Every number is written in the units chosen in the window (`LiveView::setUnits()`), also the short speeds of the table
  (`compact()`) and the unit in their headings (`speedMark()`). A change in the window applies at the next start.
- A column of the apps table grows with its longest figure (`apps()`), unless the person set its width.
- Services are named without ".service", as the window names them; the filter still matches the whole name.
- Quit and force quit are done only after `y`. Not on "Background services" and the other collections as a whole.
- The chosen row is remembered by what it is (app, process number and start time), so that sorting does not move the choice.
- Graphs start empty: nothing keeps history while the view is closed.
- Services are only shown. Starting and stopping them is in the window.
- The first two readings come 500 ms apart, then every 2 seconds. Until it is known which pages the computer has, their
  topics are asked for once.

## Keys
`?` in the view lists them; `LiveView::help()` holds that list, `LiveView::browseKey()`, `appsKey()` and `columnsKey()` do
them. Each page opens with the key shown beside it in the sidebar (`kPageKeys`): none of those keys may do anything else.

## Columns of the table of apps
`c` lists the columns of the window; Space shows or hides one, `-` and `+` change a width, the name's too, `d` is as at the
start. Without a choice, as many of the five usual ones as fit. Chosen ones are all kept, and `←` `→` move them sideways past
the name. A new size of the terminal draws again at once. The names are those of the window: "Files on drives", and graphics
memory as total, reserved and shared, also at the side of a program; a dash where the parts are not known. "Read from RAM" is measured only while its column is chosen.
The choice is kept in group "Terminal" of the window's settings file (`window/settings.md`), written when it changes;
`sensible()` drops what makes no sense.

## Unlock
`U` asks for the password with the desktop's own window, as the window's button does: `admin-access.md`. The permission is
given to this one `argussweepctl`, and given back when it ends. Without a polkit agent, such as over SSH, no password can be
asked. The processor's power needs the helper but no password.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| page | `pageDefs()` in `cli/pages.cpp` | its title, kinds, graphs, tables, topics |
| look of a page of its own | `overview()`, `processor()`, `services()`, `apps()` in `cli/draw.cpp` | |
| colour | `codeOf()` in `cli/canvas.cpp` | the terminal code of each style |
| readings drawn over time | `kGraphed` in `cli/live.cpp` | their ids |
| column of the table of apps | `columnDefs()` in `cli/rows.cpp`, `cellText()` in `cli/draw.cpp` | name, width; what it says |
| a drive's health | `deviceCard()` in `cli/draw.cpp` | shown in the drive's own box |
| app of a process | `client/app_group`: `processes/table-on-a-page.md` | |

## If something is wrong
| What you see | Look at |
|---|---|
| Boxes and graphs are "?" | the language of the terminal is not UTF-8: `locale` |
| The page stays at "Measuring…" | `backend/client-source.md`; `argussweepctl diagnostics` |
| A page is missing in the sidebar | the computer reports no device of its `kinds` |
| "Standard access" and no password window | no polkit agent in this session, or no installed package |
| The terminal stays strange | it was ended by `kill -9`: type `reset` |

## Tests
`test_live`: every page at several sizes, grouping, actions, keys, columns, long figures, the help, a drive's health, the
chosen units, hidden values. `app_screenshots` draws the two pictures of the README from invented readings. By hand: the view itself, in a
terminal.


Verified: 9a775726b853
