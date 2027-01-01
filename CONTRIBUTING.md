# Taking part

Reports, ideas and changes are welcome.

## Report a fault

Say what you did, what you expected and what happened. These help:

- `argussweepctl --version`, your distribution and Plasma version
- `argussweepctl devices TOPIC` for the part with the wrong value, and where you see the right one (a file in `/proc` or `/sys`,
  or another tool)
- `journalctl --user -u argussweepd` for faults of the service

Look through the text before you post it: device names, addresses and names of programs can be private.
A weakness that could harm people does not belong in a public report: see [SECURITY.md](SECURITY.md).

## Change the program

Start your branch from `dev`, not from `main`, which holds only released code. Branch names, version numbers and how a
release is made: [docs/RELEASING.md](docs/RELEASING.md).

1. Open [docs/context/README.md](docs/context/README.md) and read the one file about the part you change. It is written for people and
   for AI tools alike: what the part shows, which functions a value goes through, and where to look when it is wrong.
   [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) says why things are as they are.
2. Keep one change to one purpose.
3. Add a test that fails without your change.
4. Run `scripts/test.sh`. For the window, also the four runs of `tests/run-app-tour.sh` from the README.

What a change has to keep:

- A value that could not be read has a status that says so. It is never 0 and never guessed.
- Files are read with a limit, text from outside is cleaned, and memory, files and bus objects have an owner that frees them.
- Nothing blocks the window, nothing runs when it is closed, and new readings do not move anything on a page.
- Names on the bus, ids of readings and setting names do not change: other programs use them.
- Every function has a line that says what it does, unless its name says it all; `scripts/check-comments.py` lists what is missing.
- The context changes together with the code: a new feature is described, a changed one corrected, then marked as read with
  `scripts/check-notes.sh stamp FILE`. The checks fail without it.

New hardware needs little: the section "Adding hardware" in the architecture guide has the steps.

Your changes are published under the licence of the project, GPL-3.0-or-later.
