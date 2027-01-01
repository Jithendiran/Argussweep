# tests
Rules for the whole repository: /AGENTS.md. Read it first.
Which test for which change: `docs/context/backend/tests-and-checks.md`.
## How it works
The `test_` programs run with `ctest`, on sample files or a private bus, never on the real services. The `app_`
programs run the real window on an invisible KDE screen, with the real service; only `app_screenshots` shows invented
readings. The rest compares with the running computer
or needs a virtual machine and is started by hand.
## Files
- `test_base.cpp`: files, parsing, rates
- `test_collectors.cpp`: every collector against sample files
- `test_processes.cpp`: process table, details and actions on real child processes
- `test_subscriptions.cpp`: who wants what how often
- `test_media.cpp`: reconnecting to PipeWire keeps no memory (the memory checker reports it)
- `test_bluetooth.cpp`: answers of BlueZ
- `test_format.cpp`: every unit
- `test_live.cpp`: the live view of `argussweepctl` with made-up readings
- `test_hostile.cpp`: damaged samples, random input, wrong answers on the bus
- `test_bus.cpp`: service and helper with the client library, and `argussweepctl` as it is run
- `test_models.cpp`: the window's models, settings and actions
- `app_tour.cpp`: every page, with a picture; any QML error is a failure
- `app_clicks.cpp`: the main tasks with real clicks and keys
- `app_states.cpp`: every menu, dialog, tab and device; unlocking allowed, refused, cancelled, missing; every column
  heading in the pictures says what it counts
- `app_steady.cpp`: new readings change numbers, nothing else; an opened page does not jump
- `app_sweep.cpp`: by hand: every view in every set of units, or at every size from the smallest the window allows
  (`SWEEP_ONLY=about,services` opens only views whose names start so)
- `app_screenshots.cpp`: the pictures of the README, of the window and of the live view, with a made-up source of
  readings and helper and made-up names of the user and the computer; its one long fixed wait fills the window's graphs
  with a minute of history
- `mock/`: the invented hardware and programs it shows
- `app_window.h`: the real window for these programs
- `real_pointer.h`: a mouse that clicks through the desktop
- `notification_server.h`: takes the notifications of a test
- `fixture.h`: a folder that pretends to be /proc and /sys
- `helper_with_test_polkit.cpp`: the helper with a stand-in for polkit, never installed
- `run-app-tour.sh`: starts the `app_` programs: `BUILD PICTURES [clicks|steady|states|screenshots|sweep|part|page...]`
- `tour-session.sh`: what it runs inside the invisible screen
- `accuracy.sh`: by hand: about 190 values against `/proc`, `/sys`, `ps`, `ss`, `systemctl`, `lsusb`, `lspci`, `pw-dump`,
  `bluetoothctl` and UDisks2; plays silence and keeps every processor thread busy for a few seconds
- `accuracy.py`: the comparisons it makes
- `unlock-vm.sh`: by hand: installs the package in a throwaway machine and unlocks with a real password
- `unlock-vm/`: what runs inside that machine
## Do not
- Do not touch the real settings, services or processes of the person who runs a test; start a harmless one.
- Do not wait a fixed time where a condition can be waited for.
## Done when
`ctest` reports no failure with the memory checkers on, and the `app_` programs report 0 problems.
## Traps
- A window gets its new size a moment after `resize()`: wait for it before opening a page whose first frame is looked at.
- A window that is fading out still takes clicks: wait until its `visible` is false.
- A list keeps retired rows that still count as visible: ask it with `itemAtIndex`, do not search for them.
- Kernel threads change their names while they work: choose one that is not a `kworker`.
- A long list has rows below the window, where a click does nothing: `item()` may find one of them; `test::findAll` does not.
Verified: 695760ef0492
