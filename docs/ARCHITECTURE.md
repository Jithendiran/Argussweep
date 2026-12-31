# Argussweep: how it is built

For people who change this program. How to talk to it from another program: `API.md`.

## The parts

```
app/      Qt window (QML + models)        cli/   command-line client
   \                                       /
    client/   Qt types, D-Bus calls, number formatting
        |                         \
        |  session bus             \  system bus, polkit decides
        v                           v
    service/  argussweepd        helper/  argussweep-helper
        |     (runs as you)             |     (runs as root, only while needed)
        +------------- bus/ ------------+     sd-bus wrappers, message layout, log
                        |
                      core/                   reads Linux; knows nothing about D-Bus or Qt
```

Dependencies point down only. `core/` can be used alone by any C++ program; every other language uses D-Bus. The window is one
client of several possible ones: nothing below `app/` knows how a value is shown.

How each part works, function by function, is in [context/](context/README.md): one file for each module, page and graph. The way of
one value from Linux to the screen is [context/value-path.md](context/value-path.md). This file says why it is built so.

## Decisions that matter

**One thread, one event loop, no locks.** The service reads everything in about 10 to 20 ms once per second. A second thread would
add locks and data races and win nothing. The app asks asynchronously, so a slow answer never blocks the window.

**Only what someone looks at is read.** A page subscribes to its topics. A sleeping graphics card is not woken up. The hardware is
read as long as the window exists, also while it is hidden, so that the graphs have no gap (`kAlwaysRead` in `app/session.cpp`); lists of
programs and services only while they are seen. Once a minute the window looks which parts the computer has.

**Nothing runs when the app is closed.** There is no autostart and no timer of systemd. D-Bus starts the service at the first call.
It watches each client on the bus, so also a window that crashed is noticed: two seconds after the last one has left, the service
ends. The helper does the same.

**Clients fetch, the service does not push data.** `Sampled` is a tiny signal to subscribers only. A slow client skips samples
instead of filling a queue.

**Graph time follows the readings.** The app keeps timestamps from its monotonic clock and plots the samples within the
configured span, independent of the refresh interval. History is bounded to five minutes and expires after an interruption.
Package power is recorded from the helper reply.

**A process is its number plus its start time.** Linux reuses process numbers. `ProcessHandle` opens the folder `/proc/PID` once,
compares the start time, and then uses only that open folder; signals go through a pidfd. An action can therefore never hit a new
process that got an old number. Priority and thread choice have no pidfd version in Linux: the identity is checked immediately
before the call, and a very short gap remains.

**A missing value is never 0.** Every reading has a status: ok, waiting, needs administrator, not reported, failed.

**Root is small.** The window and the service run as you. The helper has eight calls, checks polkit for each, never writes a file,
has no network and keeps only five root rights (`data/helper.service.in`). The app calls it directly: if the service did it, every
program of yours could use the permission the app was given. "Lock" gives the permission back to polkit. While unlocked, the
process list comes from the helper. Questions repeated in the background never open a password window: they lock instead.

**Drive health is what UDisks2 already knows** (`service/drive_health`). UDisks2 runs as root, asks the drives and lets every
user read the answers, so Argussweep needs no right of its own and writes nothing to a drive. The service asks when it starts and
then every minute while someone looks, and keeps the last answers, so that the card is there when the page opens.
The verdict is Argussweep's own (`core/collectors/drive_health.cpp`), because a drive calls itself healthy long after it
has started to lose data: any count of failed reads, bad sectors or data errors says "Watch"; the drive's own failure
warning or under 10 % life left says "Back up now". Nothing is saved, so it cannot say whether a count is growing.

**A page is not empty before its first answer.** After a change of topics the client is not `settled` until every new topic was
answered once; the app shows loading until then, not "no device".

**New readings change numbers and nothing else.** An earlier version built parts of a page again with every reading, which could be
seen as a flicker, and lost the place in a list. The rule now: what a `Repeater` shows is a fixed description, a list of texts or a
C++ model, never an array made from readings. All list models derive from `SyncedListModel`, which turns the shown rows into the new
ones with single insertions, removals and changes. `ReadingRef` stays silent when its value is the same. Amounts have a fixed place
that is wide enough for the longest one, so nothing wraps. `app_steady` looks at every item of every page while readings arrive.

**Details open at the side of the page** (`InspectorFrame.qml`), the same way for processes, services, devices and drives, so the
list stays in view. In a narrow window they cover the page.

**A password is only for what is private:** other users' and root's processes, and the kinds of memory Linux keeps for itself.
Facts about the computer are shown without one. Memory modules come from udev's database and the Wi-Fi rate from the kernel
(`core/base/wifi`), both open to every user. Processor power is readable by root alone, so the helper gives it without a password to
the person at the computer (polkit action `.hardware`). Linux keeps power from other users because fine measurements of it can leak
secrets (CVE-2020-8694), so the helper reads it at most once per second. The kinds of kernel memory list Linux's own records, so
they need the password (`.read`); the helper reads them at most every 2 seconds.

**All readings are named once,** in `core/metrics.def`: id, label, unit, access, section, source, explanation. The enum, the D-Bus
answer to `Describe`, and the app's labels come from it. Duplicate ids stop the compiler. The section (live, total, configuration,
hardware, health) lets a page show a reading it does not know in the right place.

**Pages of hardware are descriptions, not files.** `Hardware.qml` lists for each part of the computer which blocks its page has;
`DevicePage.qml` and about ten blocks draw them all (`context/window/blocks.md`). This is the split of model, view and controller here:
`core` and the models have the data, the blocks the look, and the description says which data goes into which look.

**The look belongs to the desktop, the data has its own colours.** Backgrounds, text, fonts, app icons and controls come from KDE's
settings, and there is no theme setting. Each part of the computer has one fixed colour, with a light and a dark version, in
`app/qml/Tones.qml`: taking the desktop's accent colour made every graph grey for people with a grey accent. Cards, tiles, meters,
tables and values are small shared pieces, so a change of style is made once.

**Memory is shown as five parts that add up to all of it:** apps, Linux kernel, file cache, shared and RAM drives, unused
(`collectors/memory.cpp`). Linux counts RAM drives as cache; they cannot be freed, so they are a part of their own. The kernel's
own memory is one sum in `common.cpp`; thread stacks are inside `VmallocUsed` and counted once.

**Icons come from the icon theme of the desktop,** for apps, parts of the computer and buttons (`Session.themedIcon`,
`Hardware.themeIcons`). For what a theme does not have, the app brings line drawings of its own (`app/glyphs/`, 24 x 24), which
`app/glyphs.cpp` adds to KDE's icon loader under names that begin with `argussweep_`. Every drawing needs the `ColorScheme-Text`
style of the others, or it is dark on dark. A button shows what a click does (an open lock beside "Unlock"); a closed lock marks a
value that is protected.

**Menus are the desktop's own** (`app/desktop_menu`, a real `QMenu`), so they have its blur, shape and animation. A menu of Qt Quick
is painted inside the window, where the desktop cannot blur what is behind it. `app/text_menu` gives every text field the same
kind of menu. Write `DesktopMenu { MenuEntry { … } }` in QML. (Qt's `Qt.labs.platform` menus crash when entries change.)

**Every label is a `PlainLabel`.** Programs, drives and USB devices choose their own names, and Qt's usual label shows a name with
HTML in it as a small web page. For texts inside KDE's own controls, `Session.formatter.plain(name)` does the same.

**Lengths come from `Sizes.unit`,** which grows with the desktop's font. Kirigami's grid unit is always 18 pixels.

**The theme may change while the app is open. Never make items depend on it:** no colour or font inside a `model:`, and no
`Loader` that a colour switches. While Kirigami tells all items about a new colour, making or deleting one ends the app with a
crash (Kirigami 6.13). Name the colour in the description (`tone: "cpu"`) and look it up in the item.

**Messages are notifications of the desktop** (`app/notifier`, `data/app.notifyrc.in`), so its position, sound and "do not
disturb" apply. Only what belongs to a place in the window (no service, unlock) is shown there. When "Unlock" cannot work
because the helper is not installed, a dialog says what to run; `start.sh` passes the command in `ARGUSSWEEP_INSTALL`.

**Names are for people, codes stay in the details.** Limits, states and sensors have words (`core/process/lists.cpp`, `handle.cpp`,
`collectors/sensors.cpp`). A graphics card has the name it is sold under (`amdGraphicsName`, else the part in brackets of
`pci.ids`). A name Linux cut off at 15 characters is completed from the command line, also for scripts.

**One process table, filtered per page.** `ProcessModel` filters and sorts, `ProcessTable.qml` draws, and `Hardware.qml` (`tables`)
says for each kind of device which filter and columns it gets.
Where a computer can have several of a kind (drives, network adapters, graphics), the table lists only those using the chosen one:
each process carries a short list of the devices it uses (`DeviceUse`), filled from its open files (`statx` with
`AT_STATX_DONT_SYNC`, so that a dead network drive is never contacted), its sockets' adapters and the graphics driver's files.
What Linux does not count per device (bytes per drive) is not made up: the columns stay totals and the page says so.
Icons follow the reading `device.type`; `Hardware.looks` in QML names the icon and colour of each code. Fans and USB devices have no
such table: Linux does not say which program uses them.

**Network use per process comes from Linux's socket list** (`core/process/sockets`, netlink `sock_diag`), matched to processes by the
socket numbers in `/proc/PID/fd`. Only TCP has byte counts. Connections inside this computer are left out. The helper does the same
for other users' processes, which is why it may open a netlink socket.

**Units are chosen once and used everywhere.** The service only speaks bytes, hertz and degrees Celsius. `client/format` turns them
into the unit chosen for memory, drive sizes, drive speed, network speed, temperature and clock speed, and also picks the graphs' top
value, so that the axis shows round numbers in that unit.

**The display name is one line** in `cmake/Product.cmake`. Bus names and file names stay the same if it changes.

## Memory safety

* File descriptors, bus messages, events and PipeWire objects are owned by RAII types. There is no `new`/`delete` pair by hand.
* Files are read with a limit (`core/constants.h`), lists are cut at 2,000 rows and say so.
* Text from other programs is cleaned of control characters and shown as plain text, never as HTML.
* Release builds have `_FORTIFY_SOURCE=3`, libstdc++ assertions, stack protection, full RELRO. Warnings are errors.
* Tests run with AddressSanitizer and UndefinedBehaviorSanitizer; the parsers also get 100,000 random inputs.

* Random damage of whole samples and wrong D-Bus answers are tests too (`test_hostile`): they end in "no value", never in a crash.
* Freed memory is filled with rubbish in the window's tests (`MALLOC_PERTURB_`). The sanitizers cannot see mistakes inside the
  desktop's own libraries; this can.

## Security: what an attacker could try

| Attempt | What stops it |
|---|---|
| Use the helper to get root | It has eight calls, all of them named; none takes a path or a command, writes a file or starts a program. No network, five root rights, 64 MB (`data/helper.service.in`) |
| Measure processor power finely to guess another program's secrets | Partly stopped: only the person at the computer, at most one new value per second |
| Another program of yours uses the permission you gave the app | The permission belongs to the one process that asked, by number and start time. `unlock-vm.sh` tries it: refused. After "Unlock" the app also cannot be read or steered with a debugger (`PR_SET_DUMPABLE`) |
| Look only, then end a process of root | Two permissions: `read` never includes `control` |
| Reuse the number of an ended process | Open folder, start time and pidfd; a thread must still belong to its process |
| A program names itself with HTML, to look like part of the app or to load a picture from the internet | Plain text everywhere, and the window has no network at all (`app/offline.h`). `app_clicks` tries both |
| A name that is written backwards or hides letters | Control and direction characters are replaced (`core/base/parse.cpp`) |
| Wrong answers on the session bus | Types are checked before reading (`client/types.h`); at worst the values are wrong |
| Fill the memory with endless files or thousands of processes | Reading has limits; lists are cut and say so |

What stays: a hostile program that already runs as you can influence your other programs in many ways, also this one, and can show
a password window of its own. A name can still *say* something misleading. Names of sound and camera users come from PipeWire,
where each program names itself; that a program holds the camera open is read from Linux and is certain.

## Resource use

Measured with version 0.7, before the present window, on Debian 13 with Plasma Wayland on a desktop processor with 6 cores. Overview, Apps and processes, and Graphics used about
80–89 MiB of proportional memory in the window and 1.5–1.7 MiB in the daemon. Resident memory was 206–212 MiB and
6.6–6.9 MiB respectively. Proportional memory splits shared pages among their users.

In a separate short run on Apps and processes, window and daemon together averaged about 5.3%, 1.8%, and 0.6% of
one logical CPU at one-, two-, and five-second intervals. These are samples on the local desktop, with concurrent
system activity. The [improvement plan](IMPROVEMENT-PLAN.md) describes how to measure and reduce the costs under load.

## Adding a reading

1. Add one line to `core/metrics.def`.
2. Return it from the collector it belongs to (`Reading::maybe` turns "no value" into the right status).
3. Add the kernel's file to the sample files in `tests/test_collectors.cpp` and compare the value, also without the file.
4. Name it in the context file of its part, in `docs/context/hardware/`: what it is, its file and how it is worked out.

The service, the command line and the details at the side show it without further changes. To have it in a certain place of a page,
name it in `Hardware.qml`.

## Adding hardware

What the new part has in common with others is there already; only what is special about it is written.

| Step | Where | What |
|---|---|---|
| 1 | `core/topics.def` | one line: the topic a client asks for |
| 2 | `core/metrics.def` | one line for each reading that does not exist yet |
| 3 | `core/collectors/NAME.cpp` | a class that implements `Collector`, and `makeNAMECollector()`. `appendIdentity` adds driver, module and place |
| 4 | `core/collectors/hardware.def`, `core/CMakeLists.txt` | one line each |
| 5 | `app/qml/Hardware.qml` | an entry in `pages`: title, kinds, blocks. For its programs a `ProgramsBlock` with an entry in `tables` |
| 6 | `app/qml/Tones.qml`, `Hardware.themeIcons` | its colour and its icon |
| 7 | `tests/test_collectors.cpp`, `docs/HARDWARE.md` | sample files with the values they must give; what is covered |
| 8 | `docs/context/hardware/NAME.md` | the page, its graphs, the functions, the files of Linux, and usual faults; one line in `docs/context/README.md` |

The command line and other D-Bus clients have the new part after step 4, without any change. The sidebar shows it only on computers
that have one, because of `kinds`. No other file has to know: if one does, the design has a fault that should be fixed first.
A block of its own is needed only for a look no block has. A new sort of an existing thing (another USB device) needs a code in
its collector and an entry in `Hardware.looks`.

## Another window, or another program

`client/` is for any Qt window: give its `MonitorSource` the topics and read devices and processes. For other languages `API.md`
describes the same service. Nothing of it depends on the window of this repository, so a second one can be added beside `app/`.

## Find a fault

`context/README.md` has a table "What you see" that leads to the file of the module.

| Question | Answer |
|---|---|
| What does the service read? | `argussweepctl devices cpu`, `... process PID`, `... top` |
| Is it slow? | `argussweepctl diagnostics`: time per topic and memory of the service |
| What does it do? | `ARGUSSWEEP_LOG=debug` in the environment of `argussweepd`; `journalctl --user -u argussweepd` |
| Who ended a process as administrator? | `journalctl -u argussweep-helper` |
| Is it the window or the reading? | compare with `argussweepctl`: it uses the same client library without any window |

## Tests

`README.md` has the commands, `tests/AGENTS.md` says what each program checks. Three kinds:

* **Parts alone** (`test_…`): sample files, real child processes, made-up answers. Built with the memory and undefined-behaviour
  checkers. Unplugged devices, damaged texts and wrong answers on the bus are part of them.
* **Parts together** (`test_bus`, `app_…`): the real service and the real window on a private bus and an invisible screen, with real
  clicks. Any warning of QML is a failure.
* **Against the truth** (`accuracy.sh`, `unlock-vm.sh`, by hand): values compared with Linux's own tools on a running computer, and
  the installed package with a real password in a virtual machine.
