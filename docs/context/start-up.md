# From the start to the end: processes, threads, who starts whom

## What it does
Shows the program as a whole: which processes there are, how they come up, what happens until the first values are seen, and how
everything ends. The way of one value after that is `value-path.md`.

## Sources
- `app/main.cpp`: the first lines of the window
- `service/main.cpp`: the first lines of the service
- `helper/main.cpp`: the first lines of the helper
- `cli/main.cpp`: the command line

## The processes
| Process | Runs as | Started by | How many | Its job |
|---|---|---|---|---|
| `argussweep` | you | you | one for each window | shows; reads nothing from Linux itself |
| `argussweepd` | you | systemd of your session, because D-Bus asks it to | one for each person logged in | reads Linux for every window and command line |
| `argussweep-helper` | root | systemd of the computer, because D-Bus asks it to | one for the computer | reads what only root may read; needs the installed package |
| `argussweepctl` | you | you | one for each command | shows the same readings as text, then ends; `top` in a terminal stays until `q` |

There can be only one service and one helper, because a bus name has one owner: a second copy cannot take the name and ends.
None of them starts another process itself. The window does not know where the service's program is; it only knows its bus name.

## Threads
Service and helper have one thread each. It waits in the event loop (`runEventLoop()`) for a call or a timer, does the work, and
waits again. The window's own code also runs in one thread. Qt adds its own for D-Bus, for QML and for drawing: 9 threads were
counted in a window without a screen. No code here makes a thread, so no lock is needed anywhere.

## Call stack
```
you               argussweep                      dbus-daemon and systemd          argussweepd
 | open the app    |                                    |                               |
 |---------------->| 1 main: refuses root               |                               |
 |                 | 2 DBusSource, AdminAccess, Session |                               |
 |                 | 3 Main.qml -> open(startPage)      |                               |
 |                 | 4 Session::applyTopics             |                               |
 |                 |   -> DBusSource::subscribe ------->| 5 nobody has the name:        |
 |                 |      calls Describe, Subscribe     |   the calls wait, systemd     |
 |                 |                                    |   starts the program -------->| 6 main -> run: collectors,
 |                 |                                    |                               |   Sampler, MonitorService
 |                 |                                    |<-- 7 runEventLoop takes name -|
 |                 |                                    |--- the calls that waited ---->| 8 MonitorService::subscribe
 |                 |                                    |                               | 9 MonitorService::sampleNow
 |                 |<-------------- signal Sampled(number) -----------------------------|
 |                 | 10 DBusSource::fetch: GetDevices, GetProcesses ------------------->|
 |<----------------| 11 the page shows values           |                               |
 |                 |    speeds and shares say "Measuring…" until the second reading, one interval later
```
At step 4 `Session::refreshHardware()` also calls the helper, for the processor's power. That starts the helper in the same way, on
the system bus, without a password. It is asked every 2 seconds, so the helper runs as long as a window is open. Not installed: the
call fails, and only the values that need it are missing. The password comes only with "Unlock": `backend/admin-access.md`.

## The end
| What happens | Service | Helper |
|---|---|---|
| The window closes or crashes; it was the last client | the bus tells `ClientWatch`; ends after 2 seconds | the same |
| Another client is still there | goes on for that one | the same |
| The window is hidden | goes on reading the hardware for the graphs, without the lists of programs and services | goes on |
| Called, but nobody subscribed | ends after 20 seconds | ends after 150 seconds without a call |
| It crashes itself | the window shows a banner and asks again after 0.5 seconds, then less often; the call starts a new one | the next call starts a new one |

Nothing starts at login, and nothing stays after the last client: `backend/installation.md`.

## If something is wrong
| What you see | Look at |
|---|---|
| The window opens and stays at loading | step 5 to 8: `systemctl --user status argussweepd`, then `backend/client-source.md` |
| The window does not open | started as root it refuses; a fault in QML is written in the terminal |
| No processor power, "Unlock" says the helper is missing | the package is not installed: `backend/helper.md` |
| A process stays after closing | a client is still there: `argussweepctl diagnostics` counts them; `backend/monitor-service.md` |

## Tests
`test_bus`: `endsSoonAfterTheLastClientLeft()`, `comesBackAfterACrash()`, `withoutHelper()`; `app_clicks`: `theAppStartsOnEveryPage()`.


Verified: 0be6f9eec31c
