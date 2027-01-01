# Argussweep: instructions for every AI agent

This repository works on its own: nothing here may need another project. Follow these rules exactly. If a rule
blocks the task, stop and ask.

## Every task, in this order
1. Say in one sentence what you will change.
2. Read this file, then `docs/context/README.md`. It names the one context file for the task, and that file names the sources.
   Folders with an `AGENTS.md` have rules of their own.
3. Change only what the task needs.
4. Correct the context file of the module in the same change: see "Keeping the context true".
5. `scripts/test.sh`. It also checks context, notes and descriptions. Fix what it reports.
6. Report: what changed, what you ran and what it printed, what you did not test.

## Branches and versions
Work on `dev` or a branch from it, never on `main`: it holds released code only. Names, numbers and releases:
`docs/RELEASING.md`.

## Never
1. Use sudo or install anything on the computer. Give the owner the command.
2. Push. Commit built files, downloads, AI models, keys or personal data.
3. Change, delete, move or rename anything the task did not name.
4. Edit, skip or loosen a test or check to make it pass.
5. Invent a command, path, option or fact. Look it up; if you cannot, say you do not know.
6. Say "done" or "works" without output that shows it.
7. Change how something looks before the owner chose from a mock-up.

## Keeping the context true
`docs/context/` explains every module in detail, for people and any AI tool, also small ones that read nothing else.
A change is finished only when its context says how it works now.

| You did | Then |
|---|---|
| changed a feature or repaired a fault | correct call stack, tables and rules in its context file; a fault that was hard to find gets a line in "If something is wrong" |
| changed a place that "Where things live" does not name | add its line there: which place, and what it holds |
| new source file | add it to "Sources" of its module, with its job, and to the call stack |
| new reading, graph, tile or table | a row in the file of that hardware: what it shows, from which file of Linux, how it is worked out |
| new module or hardware page | a new file with the same headings, and a line in `docs/context/README.md` |
| removed something | remove it there too |

`scripts/check-notes.sh` fails when something is explained nowhere, when a name does not exist, and says STALE when sources changed
after their text was checked. Read the text, compare with `git diff`, correct it, then
`scripts/check-notes.sh stamp FILE-OR-FOLDER`. Never stamp without reading. A fact stands in one place only; others name that place.
One text for everyone: no files for a single tool or editor.

## Reproducible from an empty machine
Everything needed to reproduce the work on an empty machine is in this repository: code, tests and their data, the
scripts that make the data, and the list of what to install, with versions. What must stay out (downloads, built
files, AI models, keys, personal data) is listed with how to get or make it. Work tried elsewhere, such as in /tmp,
is not finished until it is here.

## What this is
A system monitor for KDE: C++23, Qt 6.8, Kirigami. It keeps graph samples in memory while open and has no network.
Executables and package start with `argussweep`; D-Bus uses the desktop ID in `cmake/Product.cmake`.
How each part works: `docs/context/`. Why it is built so, security, adding hardware: `docs/ARCHITECTURE.md`. The D-Bus interface
for other programs: `docs/API.md`.

## Parts, and the only direction of dependencies
`app`, `cli` -> `client` -> D-Bus -> `service`, `helper` -> `bus` -> `core`

## Commands
| Do | Command |
|---|---|
| build | `scripts/build.sh` |
| test programs with memory checkers | `scripts/test.sh` |
| a second copy beside an installed one | `scripts/start.sh` |
| Debian package in `dist/` | `scripts/package.sh` |

Exit code 3 means something is missing on the computer; the message gives the `apt install` line for the owner.
Package lists: `scripts/build-deps.txt`, and `scripts/run-deps.txt` for what only the running app needs.

## Rules of this program
- A missing value is never 0. A process is its number plus its start time.
- Only subscribed topics are read. The service does not push data.
- Bus names, file names and setting names are a public contract. Update callers and installation files together for a deliberate rename.
- Never start the app with sudo. "Unlock" works only from the installed package.
- When the app is closed nothing of it runs: both daemons end by themselves. Nothing starts at login.
- New readings change numbers only: no page is built again, no row made anew, nothing moves (`app_steady`).
- Every function has a description (`scripts/check-comments.py`), every file a line in `docs/context/`.
- Another window must be possible at any time: nothing of the look goes into `client/`, `service/` or `core/`.

## Design
The window follows `docs/design-mockup.html`; its values and app icons are placeholders. First the device, then live
values and graphs, then configuration and hardware details, and tables last. Details open at the side, on every page.
A new kind of hardware is a description made of the blocks that exist: `docs/ARCHITECTURE.md`, "Adding hardware".

## Tests
`scripts/test.sh` runs the test programs. A change to a window, menu or page also needs the real app:
`tests/run-app-tour.sh BUILD PICTURES` for every page, then the same with `clicks`, `steady` and `states`.
What each program checks: `tests/AGENTS.md`.
