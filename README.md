# Argussweep

A system monitor for the KDE desktop: what your computer is doing right now, in detail. Written in C++23 with Qt 6 and Kirigami.

- **Overview** of the whole computer, and the apps behind each number
- **Apps and processes** with processor, memory, drive, network and graphics use, open files, connections, limits and threads;
  pause, quit, force quit, change priority or processor threads; choose the table's columns and drag their widths
- **Hardware:** processor, memory, graphics, neural processor, drives, network, Bluetooth, camera and sound, fans, battery, and the
  Linux kernel itself. A page shows live values, configuration, hardware details, and the programs that use that part, where
  Linux can tell. Drives show their own health report
- **Connected devices:** everything plugged in or built in
- **Services** of systemd: see, start, stop, restart
- **Protected details** (other users' and root's processes) after a password, inside the app. Never start it with `sudo`
- **In a terminal:** `argussweepctl top` shows the same pages live, also over SSH

What it does not do:

- **No made-up values.** What a driver does not report is shown as "Not reported", never as 0.
- **No leftovers.** It does not start by itself, and when the window is closed all of its programs end within seconds.
- **No network access and no tracking.** Measurements stay in memory while the app is open and are never saved.

Colours, fonts and icons follow your desktop.

Each version with its Debian package is on the [releases page](https://github.com/Jithendiran/Argussweep/releases). What
changes from version to version: [CHANGELOG.md](CHANGELOG.md).

## Screenshots

The hardware and programs in these pictures are invented. `tests/run-app-tour.sh build pictures screenshots` makes them again;
copy `pictures/*.png` to `docs/screenshots/`.

![Overview: processor, memory, graphics and network, and the apps that use them most](docs/screenshots/overview.png)

![Apps and processes: one row for each app, with processor, memory, drive, graphics and network use](docs/screenshots/processes.png)

| | |
|---|---|
| ![Processor page](docs/screenshots/processor.png) | ![Memory page](docs/screenshots/memory.png) |
| ![Graphics page](docs/screenshots/graphics.png) | [![Storage page; click for the whole page](docs/screenshots/storage.png)](docs/screenshots/storage-full.png) |

## Parts

| Program | Job |
|---|---|
| `argussweep` | the window |
| `argussweepctl` | the same readings on the command line |
| `argussweepd` | reads Linux, runs as you, answers over D-Bus: any program can use it (GTK, Python, web …), see [docs/API.md](docs/API.md) |
| `argussweep-helper` | the small part that runs as root, started when needed: processor power without a password, other users' processes and the kernel's memory records after one |

Why it is built so, what protects it and how to add hardware: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).
How each part works, from the graph to the kernel file: [docs/context/](docs/context/README.md).

## What it needs

| To run | Why |
|---|---|
| Linux with systemd, D-Bus and polkit | processes and services, talking to the daemon, the password window |
| Qt 6.8 and KDE Frameworks 6 with Kirigami | the window |
| PipeWire | who uses the camera, microphones and speakers |
| UDisks2 (optional) | health of drives |
| BlueZ (optional) | Bluetooth devices |

Without an optional part its values are missing and the rest works. The lists of Debian packages are
[scripts/run-deps.txt](scripts/run-deps.txt) and [scripts/build-deps.txt](scripts/build-deps.txt).

## Build and install (Debian 13)

```sh
git clone https://github.com/Jithendiran/Argussweep.git && cd Argussweep
sudo apt install build-essential $(grep -hv '^#' scripts/build-deps.txt scripts/run-deps.txt)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/usr -DARGUSSWEEP_BUILD_TESTS=OFF
cmake --build build
sudo cmake --install build
```

Or make a Debian package, which is also easy to remove again:

```sh
scripts/package.sh
sudo apt install ./dist/argussweep_*.deb
sudo apt remove argussweep                      # to remove it
```

Then open "Argussweep" from the menu, or run `argussweep --page cpu`. It has to be installed for "Unlock" to work: a program
that runs as root is started only from the system's own folders.

It was tested on Debian 13 with Plasma 6 (Wayland) and AMD graphics. Intel and NVIDIA graphics and laptop batteries have not been
tested on real hardware. See [hardware coverage and remaining gaps](docs/HARDWARE.md).

## Command line

`argussweepctl top` shows the computer live in a terminal, with the same pages as the window: graphs, apps and processes with
their details, and actions on them. `?` lists the keys, `c` chooses the columns, `q` exits. It uses the units chosen in the
window. Without a desktop, such as over SSH, it cannot ask for the password of "Unlock".

![The live view in a terminal: processor, memory, graphics, network and drive, and the apps that use them most](docs/screenshots/terminal.png)

![The live view's apps page, with one app opened into its processes and its details at the side](docs/screenshots/terminal-apps.png)

```sh
argussweepctl devices cpu memory                # the readings of these parts
argussweepctl top                               # the live view; piped: the busiest processes, once
argussweepctl process PID files                 # one list of a process: threads, files, connections, environment, limits
argussweepctl --help                            # everything else
```

## Tests

```sh
scripts/test.sh                                 # all test programs, with the memory checkers
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DARGUSSWEEP_BUILD_TESTS=ON && cmake --build build
tests/run-app-tour.sh build pictures            # the real app on an invisible screen: every page, with a picture of each
tests/run-app-tour.sh build pictures clicks     # the main tasks, with real clicks
tests/run-app-tour.sh build pictures steady     # new readings change numbers and nothing else
tests/run-app-tour.sh build pictures states     # every menu, dialog and tab
```

`run-app-tour.sh` needs a KDE desktop (`kwin_wayland`). It uses a bus, a screen and settings of its own, not yours.

## Taking part

[CONTRIBUTING.md](CONTRIBUTING.md) says how to report a fault and change the program, and [SECURITY.md](SECURITY.md) where to report
a weakness. Please keep device names, addresses and names of programs out of public reports.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE).
