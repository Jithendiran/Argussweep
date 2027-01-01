# Context: how each part works

For people and for AI tools, also small ones. One file for each module: what it does, its sources, the way of a value through the
functions, every reading, the rules, where things live, and where to look when something is wrong.

## How to use it
1. Say in one sentence which thing the task is about: a page, a value, a button, a command, a program. Then take the row below that
   names this thing. For a source file: `by-source.md`.
2. Read that one file. It names the sources, and the one or two other files that matter.
3. Read only the sources it lists, at the function it names.
4. After a change, correct the file in the same change: see "Keep it true".

Do not read all files: for a task, one is usually enough. Each file stands in one row. To learn the whole program, begin with the
two files under "The program as a whole". "Not reported", "Measuring…" or a wrong number on a hardware page: the file of that hardware.
First ask `argussweepctl devices TOPIC`: wrong there too means the collector, right there means the window.

The part "Where things live" of a file lists every place that knows about one thing, such as a column. Who adds, removes or
repairs one looks at all of these places. The best model is one that exists already: search its name with `git grep`.

## Hardware: a value or device that is wrong, missing or to be added
| File | Open it for |
|---|---|
| `hardware/processor.md` | processor: usage, temperature, speed, power, cores and threads |
| `hardware/memory.md` | memory of the computer: used and free, swap, installed modules, bandwidth |
| `hardware/graphics.md` | graphics card: usage, temperature, graphics memory |
| `hardware/neural-processor.md` | neural processor (NPU) |
| `hardware/storage.md` | drives (SSD, hard disk, USB stick): read and write speed, active time, volumes, free space |
| `hardware/drive-health.md` | health of a drive (SSD, hard disk): wear, errors, the verdict "Good" or "Back up now" |
| `hardware/network.md` | network adapters: traffic, addresses, speed of a cable or Wi-Fi connection |
| `hardware/bluetooth.md` | Bluetooth: radio, paired devices, their battery and codec |
| `hardware/camera-and-sound.md` | cameras, microphones, sound outputs, and who uses them |
| `hardware/sensors.md` | fans, voltages, temperatures of the mainboard and of other chips |
| `hardware/battery.md` | battery: charge, power, health, cycles |
| `hardware/kernel.md` | Linux kernel: interrupts, modules, kernel memory, protection |
| `hardware/connected-devices.md` | page "Connected devices": USB, displays, PCI, Thunderbolt, keyboard, mainboard |

## Programs and processes
| File | Open it for |
|---|---|
| `processes/table-on-a-page.md` | the table of programs: columns, filters, sorting, grouping, sums; name and icon of an app |
| `processes/all-processes.md` | how the values of all processes are read, and which app a process belongs to; a program that is missing or has wrong numbers |
| `processes/details.md` | details of one process at the side: values, and the lists files, network, threads, limits, variables |
| `processes/actions.md` | what is done to a process: quit, force quit, pause, priority; it does nothing, "is still running" |
| `processes/network-use.md` | download, upload and connections of each program |
| `processes/memory-reads.md` | column "Read from RAM" |

## The window
| File | Open it for |
|---|---|
| `window/frame.md` | main window: sidebar and its entries, opening pages, a page that is not about hardware, popups, details at the side |
| `window/device-page.md` | a page of hardware: which blocks it has and in which order, its tables, kinds of devices: `Hardware.qml` |
| `window/overview.md` | the first page, "Overview", only: its tiles and top applications |
| `window/services.md` | page "Services": services of systemd, their list and state; to start, stop or restart one, and the question before it |
| `window/settings.md` | settings: what the user chose, such as refresh interval, units and columns; how it is saved and read again; the page "Settings" |
| `window/graphs.md` | graphs: how many minutes they show, scale, lines; a graph that is empty or jumps |
| `window/blocks.md` | how one block looks and works, on every page: tile, card, bar, table |
| `window/look.md` | every colour, icon and size; light and dark theme; a crash when the theme changes |
| `window/menus-messages-search.md` | menus, notifications of the desktop, typing to search |
| `window/session.md` | which topics the window asks for, and when; a page that is missing or loads for ever |
| `window/models.md` | why rows and numbers change in their place; something flickers or loses its place |

## Behind the window: service, helper, command line
| File | Open it for |
|---|---|
| `backend/monitor-service.md` | argussweepd, the service: its D-Bus methods, timer, clients, when it ends; it still runs after closing |
| `backend/helper.md` | argussweep-helper, the part that is root: its calls, permissions (polkit), when it ends |
| `backend/admin-access.md` | "Unlock" and lock in the window and the live view: password window, how long it stays unlocked; it fails or ends too early |
| `backend/client-source.md` | how the window calls the service, waits, tries again; "The monitor service does not answer" |
| `backend/messages.md` | what is inside a D-Bus message: fields of a process, flags, errors; event loop, log |
| `backend/readings-and-topics.md` | the list of all readings and topics: a new reading or topic, its label and explanation |
| `backend/units.md` | how every number is written, on all pages: digits after the point, units such as °C, MB or kB/s |
| `backend/command-line.md` | argussweepctl, the command line: `devices`, `top`, `process`, `metrics`, `diagnostics`, and what they print |
| `backend/live-view.md` | `argussweepctl top` in a terminal: the pages of the window drawn in text, its keys and actions |
| `backend/installation.md` | name of the whole program, version, build, package, needed packages, limits systemd sets; it works from the build folder but not installed |
| `backend/tests-and-checks.md` | which test proves what; a test or check that fails |
| `backend/base.md` | reading files, numbers and rates safely; damaged files and strange names |

## The program as a whole
| File | Open it for |
|---|---|
| `start-up.md` | which processes and threads the program has, how many, who starts each one, what ends it, what happens after a crash |
| `value-path.md` | how a value gets from Linux to the screen, for all values alike; what "Measuring…" and "Not reported" mean |

## Words
| Word | Means |
|---|---|
| topic | what a client can ask for, such as `cpu` |
| collector | reads one kind of hardware |
| device | a thing with an id, a kind, a name and readings, such as `disk:sda` |
| reading | one value of a device: id, status, value |
| status | 0 ok, 1 waiting, 2 needs administrator, 3 not reported, 4 failed |

## Keep it true
`scripts/check-notes.sh` fails when a source file, a reading or a hardware page is explained nowhere, when a file names a function,
test, file or reading that does not exist, and when sources changed after their context file was stamped (STALE).
- Changed code: read the context file again, correct the call stack, tables and rules, then
  `scripts/check-notes.sh stamp docs/context/FOLDER/FILE.md`. Never stamp without reading.
- A place that "Where things live" does not name, but that had to be changed: add its line.
- New source file: add it to the "Sources" of the file of its module, and to the call stack.
- New module: a new file with the same headings, and one row in a table above, in the words of a person who has the task.
- A fault that took long to find: a line in "If something is wrong".
- At most 150 lines for each file. Longer means two modules.
