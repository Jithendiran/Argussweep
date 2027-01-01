# Names, build, installation and starting

## What it does
Everything outside the programs' code: their names, how they are built, which files are installed, and who starts what. Nothing starts
at login. D-Bus starts both background programs at the first call, and they end when nobody uses them.

## Sources
- `cmake/Product.cmake`: name, version and bus names, written once
- `cmake/product.h.in`: the same names for C++
- `cmake/Hardening.cmake`: C++23, warnings as errors, protection of release builds, memory checkers for tests
- `CMakeLists.txt`: the whole; each folder has one for its part
- `data/monitor.service.in`, `data/monitor.dbus.in`: the service of the user
- `data/helper.service.in`, `data/helper.dbus.in`, `data/helper.conf.in`, `data/helper.policy.in`: the helper of root
- `data/app.desktop.in`, `data/app.notifyrc.in`: the window
- `data/icons/`: the icon of the app in every size
- `scripts/build.sh`: builds into `build/`
- `scripts/start.sh`: a second copy beside an installed one
- `scripts/package.sh`: Debian package in `dist/`
- `scripts/common.sh`: what the scripts share
- `scripts/build-deps.txt`: Debian packages for building and testing
- `scripts/run-deps.txt`: Debian packages only the running app needs

## Installed files
| Template in `data/` | Goes to | Job |
|---|---|---|
| `app.desktop.in` | `applications/` | menu entry |
| `app.notifyrc.in` | `knotifications6/` | kinds of notifications |
| `monitor.dbus.in` | `dbus-1/services/` | the session bus starts argussweepd |
| `monitor.service.in` | `lib/systemd/user/` | its limits: low priority, 128 MB, no internet |
| `helper.dbus.in` | `dbus-1/system-services/` | the system bus starts argussweep-helper |
| `helper.service.in` | `lib/systemd/system/` | its limits: five rights of root, 64 MB, writes nothing, no network |
| `helper.conf.in` | `dbus-1/system.d/` | who may talk to it: everyone, polkit decides |
| `helper.policy.in` | `polkit-1/actions/` | three permissions: `.read` and `.control` need a password, `.hardware` does not |
| `icons/` | `icons/hicolor/` | the icon of the app |

## Call stack
```
build:    scripts/build.sh -> cmake -> Product.cmake -> generated/product.h and the files of data/ -> ninja
session:  first call to ...Monitor1 -> dbus-daemon -> systemd --user -> argussweepd.service -> service/main.cpp
root:     first call to ...Helper1  -> dbus-daemon -> systemd -> argussweep-helper.service -> helper/main.cpp
```

## Rules
- A bus name, a file name or an action name is public. It changes only with a new major version.
- The display name is one line in `Product.cmake`; bus and file names stay when it changes.
- `ARGUSSWEEP_INSTANCE=Devel` makes a second copy with its own title, bus name and settings. The helper keeps its name: it exists
  only when installed.
- No `WantedBy`, no autostart, no timer.
- No further right for the helper without a row in `docs/ARCHITECTURE.md`, "Security".
- Scripts never use sudo and download nothing. Exit code 3: something is not installed; the message has the command.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| name of a program, bus or settings file | `cmake/Product.cmake` | the name; `cmake/product.h.in` and the files of `data/` take it from there |
| version | `PRODUCT_VERSION` and `PRODUCT_VERSION_STAGE` in `cmake/Product.cmake` | for the programs and the package; when to change them: `docs/RELEASING.md` |
| source file | `CMakeLists.txt` of its folder | that it is built; QML files are in `QML_FILES` of `app/CMakeLists.txt` |
| limit of memory, tasks or rights | `data/monitor.service.in`, `data/helper.service.in` | the limit, kept by systemd |
| package it needs | `scripts/build-deps.txt`, `scripts/run-deps.txt` | to build and test; to run |

## If something is wrong
| What you see | Look at |
|---|---|
| "Unlock" does not work from a build folder | normal: polkit reads actions only from `/usr/share`. Install the package |
| Service does not start after installing | `busctl --user list`; the name in `monitor.dbus.in` and `product.h` must be the same |
| An icon or QML module is missing at the user's | `scripts/run-deps.txt`: such parts are found only when the app runs |
| A new QML file is "not a type" | it is not listed in `app/CMakeLists.txt` |
| Speeds or connections are empty only in the installed copy | `RestrictAddressFamilies` in `monitor.service.in` |

## Tests
`scripts/test.sh`; a build from an empty folder without a warning; `tests/unlock-vm.sh` after a change to a file for the helper.


Verified: ed0e480b8497
