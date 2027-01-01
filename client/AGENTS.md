# client: what Qt programs use to talk to the daemons
Rules for the whole repository: /AGENTS.md. Read it first.
In detail: `docs/context/backend/`: `client-source.md`, `admin-access.md`, `units.md`.
## How it works
Turns the D-Bus interfaces into Qt types, never blocks, and writes numbers in the chosen units. The window knows only
`MonitorSource`: D-Bus in the app, fixed values in tests. Any other Qt window can use this library as it is.
`settled()` is false until every wanted topic was answered once: a page shows "loading" then, not "nothing here".
When the service goes away, `DBusSource` tries again, each time a little later.
## Files
- `monitor_source.h`: the interface a window gets its readings from
- `dbus_source`: that interface over D-Bus
- `dbus_calls.h`: one asynchronous call with a typed answer
- `types`: devices, processes and readings as Qt types, checked while they are read
- `format`: units, numbers and round values for graphs
- `unit_settings`: the unit choices as the settings file keeps them, for the window and the command line
- `app_group`: which app a process belongs to and its name, for the window and the terminal; name of a user
- `admin_access`: unlock, lock, and what the helper answers without a password (processor power); the kinds of kernel memory once unlocked
## Do not
- Do not call the daemons synchronously.
- Do not convert units anywhere else: the service speaks bytes, hertz and degrees Celsius.
## Done when
`scripts/test.sh` passes, `test_format` and `test_hostile` included.
## Traps
- A wrong answer on the bus must end in "no value", never in a crash.
- A question repeated in the background must not open a password window (`Window::Never`).
Verified: 44c3e574b653
