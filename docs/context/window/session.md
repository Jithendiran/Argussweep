# Session: what all pages share

## What it does
One object for the whole window. It asks for the hardware and the topics of the open page, joins the service's readings with the helper's, knows
which parts this computer has, and tells the models when something is new. `main.cpp` makes it before the window.

## Sources
- `app/session.cpp`: `Session`
- `app/session.h`: its class, and what QML can use of it
- `app/main.cpp`: start: refuses root, makes source, admin access, session and window
- `app/offline.h`: pages cannot reach the internet
- `app/about.h`: name, version, licence, author and the contact address
- `app/qml/AboutDialog.qml`: the popup "About" that shows those

## Call stack
```
start:   main -> DBusSource, AdminAccess, Session (Settings, Formatter, History, ProcessActions, ServiceActions, Notifier)
         -> Main.qml -> open(startPage)
page:    Page.topics -> Binding in Main.qml -> Session::setTopics -> applyTopics -> MonitorSource::want
devices: MonitorSource::devicesChanged -> History::record, Session::mergeDevices -> Session::devicesChanged -> every model and ref
hidden:  Binding windowVisible -> Session::setWindowVisible(false) -> want without the topics of the page; the hardware goes on
closed:  the app ends -> nobody asks -> the service and the helper end by themselves
```

## The four jobs
| Job | Functions | How |
|---|---|---|
| what is read | `setTopics()`, `setWindowVisible()`, `applyTopics()` | always the hardware (`kAlwaysRead`), so that graphs go on and a page is complete at once. The topics of the page (processes, services) only while the window is seen |
| which parts exist | `lookAround()`, `finishLook()` | at the start and every 60 seconds `sensors` is read, until all has answered; they take long, so afterwards only when the computer has fans or board sensors. The kinds found are `Session.kinds`: the sidebar shows only those pages |
| readings of root | `refreshHardware()`, `mergeDevices()` | every 2 seconds. The helper's `cpu.power` takes the place of "needs administrator". The kernel's memory records are added as devices, only while unlocked, seen and on a page with topic `kernel` |
| processes | `refreshProcesses()` | only while seen. Locked: the service's list. Unlocked: the helper's list, from its second answer on, because the first has no speeds. On a page with topic `memory-reads` also what each reads from RAM |

`state()` is Connecting until all that was asked for at the start is answered (`settled()`, and no device whose kind ends in
"-status" says "waiting"): an empty page would be a guess. Later it stays Live, so that no note vanishes and nothing moves.
A table of programs has its own sign for this: `processesKnown` is false until the first list is there.

For QML: `text(device, metric)` and `number(device, metric)` give one value, `help(metric)` what it means. A binding must also name `Session.revision`, which
counts new readings, or it is never evaluated again. A single value on a page is better a `ReadingRef`: `window/models.md`.

## Rules
- `m_adminGeneration` goes up with each new page, lock and hide. An answer of the helper with an older number is dropped.
- Locked means gone: `m_adminProcesses` and the kernel's records are cleared, not only hidden.
- A question to the helper is not repeated while the last one is on its way.
- `offline.h` answers every request of a page with nothing. Do not remove it: a name with a picture in it could call home.
- `main()` ends when the user is root.

## If something is wrong
| What you see | Look at |
|---|---|
| A page is missing in the sidebar | its kind is not in `Session.kinds`: does `argussweepctl devices TOPIC` show it? Then `finishLook()` |
| A page of a missing part is there | `always` in `Hardware.qml` |
| "Loading" for ever | a "-status" device that stays "waiting", or `settled()` in `backend/client-source.md` |
| A list of programs stands still | the window is hidden or minimised: `Session::setWindowVisible()` |
| Package power is empty | `Session::refreshHardware()` and `backend/helper.md` |
| A binding with `Session.text()` never changes | it does not name `Session.revision` |

## Tests
`test_models`: `aHiddenWindowReadsNoLists()`, `whatThisComputerHasIsFoundOut()`, `protectedDetailsAreLockedAtFirst()`;
`app_clicks`: `thePagesCannotReachTheInternet()`, `aHiddenWindowKeepsItsGraphs()`; `app_tour` for each page.


Verified: ade8f41ed7d6
