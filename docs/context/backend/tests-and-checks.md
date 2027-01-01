# Tests and checks

## What it does
Says which test proves what, how to run one, and how these notes are kept true.

## Sources
- `tests/`: all tests; `tests/AGENTS.md` lists each file
- `scripts/test.sh`: checks and test programs, with the memory checkers
- `scripts/check-comments.py`: every function says what it does
- `scripts/check-notes.sh`: folder notes; calls the next one
- `scripts/check-context.py`: these context files
- `.github/workflows/tests.yml`: the same on the internet for each push

## Which test for which change
| Changed | Run |
|---|---|
| `core/base` | `test_base`, `test_hostile` |
| a collector | `test_collectors`; by hand `tests/accuracy.sh` |
| `core/process` | `test_processes`; by hand `tests/accuracy.sh` |
| `service/`, `bus/`, `helper/` | `test_bus`, `test_subscriptions`, `test_bluetooth`, `test_media`, `test_hostile`; by hand `tests/accuracy.sh` |
| `client/` | `test_format`, `test_bus` |
| `cli/` | `test_live`, `test_bus` |
| a model or setting | `test_models` |
| anything in `app/qml/` | `tests/run-app-tour.sh BUILD PICTURES`, then with `clicks`, `steady` and `states` |
| `data/helper.*` | `tests/unlock-vm.sh` in a virtual machine |
| sizes, long texts or units, before a release | `tests/run-app-tour.sh BUILD PICTURES sweep units`, then `sweep layout` |
| the look, for the pictures of the README | `tests/run-app-tour.sh BUILD PICTURES screenshots`, then copy the `.png` to `docs/screenshots/` |

## Call stack
```
scripts/test.sh -> check-comments.py -> check-notes.sh -> check-context.py -> cmake (sanitizers) -> ctest
one program:  ctest --test-dir build-tests -R test_models --output-on-failure
one function: dbus-run-session -- build-tests/tests/test_models groups
the window:   run-app-tour.sh -> tour-session.sh -> kwin_wayland without a screen -> app_tour, app_clicks, app_steady, app_states, app_screenshots, app_sweep
```
`fixture.h` makes a folder that looks like `/proc` and `/sys`: a collector gets it through `SystemPaths`. No test touches the real
services, settings or processes. The helper is tested with a stand-in for polkit (`helper_with_test_polkit.cpp`).

## Rules
- A fault gets a test that fails before it is repaired.
- Never loosen a test to make it pass. Never wait a fixed time where a condition can be waited for.
- Memory errors, warnings of QML and undescribed functions are failures.

## If something is wrong
| What you see | Look at |
|---|---|
| "STALE" | sources changed after their notes were checked: read, correct, then `scripts/check-notes.sh stamp FILE` |
| "is in no context file" | a new source file: add it to `Sources` of a file in `docs/context/`, and describe it |
| "say what it does" | the function has no comment above it |
| Exit code 3 | something is not installed; the message has the command |
| `app_steady` reports something that moved | a place without a fixed width: `window/blocks.md` |


Verified: f992d4992347
