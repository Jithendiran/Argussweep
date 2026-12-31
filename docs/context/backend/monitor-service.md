# The service: argussweepd

## What it does
A program that D-Bus starts at the first call and that ends when nobody uses it. It runs as the user. Clients subscribe to topics;
it reads them as often as the fastest client wants, on one thread, and signals `Sampled`. Clients then fetch.

## Sources
- `service/main.cpp`: start; refuses to run as root
- `service/monitor_service.cpp`: the D-Bus methods and the timer
- `service/monitor_service.h`: the class `MonitorService`
- `service/subscriptions.cpp`: who wants what how often; no D-Bus in it
- `service/subscriptions.h`: the class `Subscriptions`

## Methods
| D-Bus call | Function | What it does |
|---|---|---|
| `Describe` | `MonitorService::describe()` | the catalogue |
| `Subscribe` | `MonitorService::subscribe()` | remembers client, interval, topics; returns the interval in use |
| `Unsubscribe` | `MonitorService::unsubscribe()` | |
| `GetDevices` | `MonitorService::getDevices()` | the last sample of the topics named |
| `GetProcesses` | `MonitorService::getProcesses()` | the last scan |
| `GetProcessDetails`, `GetProcessList` | `MonitorService::getProcessDetails()`, `MonitorService::getProcessList()` | read now: `processes/details.md` |
| `ControlProcess` | `MonitorService::control()` | `processes/actions.md` |
| `GetDiagnostics` | `MonitorService::getDiagnostics()` | own memory, clients, interval, time for each topic |

Types of the messages: `backend/messages.md` and `docs/API.md`.

## Call stack
```
start:  main -> run -> makeHardwareCollectors() + MediaStreams, BluetoothDevices, DriveHealth, SystemdUnits -> Sampler
        -> MonitorService::MonitorService -> runEventLoop()
call:   MonitorService::handle -> guarded() -> ClientWatch::add() -> the method
timer:  MonitorService::subscriptionsChanged -> MonitorService::startTimer
        MonitorService::onTimer -> MonitorService::sampleNow -> Sampler::sample -> signal Sampled to each subscriber
end:    ClientWatch::nameLost -> MonitorService::clientLeft -> MonitorService::removeClient -> IdleTimer::endSoon()
```

## Times
- A new wish is read at once, but at least 500 ms after the last reading: shares over a few milliseconds would be wrong.
- The next reading is counted from the end of the last one. A slow computer gets fewer readings, never a queue.
- No subscriber: all readers rest. It ends 2 seconds after the last client left the bus, or after 20 seconds without a call.

## Rules
- No thread, no lock, no waiting for another daemon inside `collect()`.
- Never push data. Never call the root helper from here: every program of the user would get what the app was allowed.
- An exception in a reading is logged and the next one is tried.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| D-Bus method | `kInterface` in `service/monitor_service.cpp` | its name, its types, and its function through `MonitorService::handle`. Clients can call only what stands in this table |
| | the function in `service/monitor_service.cpp`, declared in `service/monitor_service.h` | what it does |
| | `client/dbus_source.cpp` | the call, for the window and the command line |
| | `docs/API.md` | its description for other programs |
| | `tests/test_bus.cpp` | its test |
| end when nobody subscribes | `kIdleSeconds` in `service/main.cpp` | 20 seconds |
| end after the last client left | `kSoonSeconds` in `bus/bus.cpp` | 2 seconds, for the helper too |
| least time between two readings | `kMinIntervalMs` in `core/constants.h` | 500 ms |

## If something is wrong
| What you see | Look at |
|---|---|
| Service does not start | `journalctl --user -u argussweepd`; started as root it refuses |
| Does not end | a client is still subscribed: `argussweepctl diagnostics` shows how many |
| Reads too often | another client asked for a shorter interval |
| "InvalidArgument" | `readTopics()`: a topic name that does not exist |
| To see everything it does | `ARGUSSWEEP_LOG=debug` in its environment |

## Tests
`test_subscriptions`: `fastestClientAndAllTopics()`; `test_bus`: `changesDoNotCrowdReadings()`, `wrongTopicIsRefused()`,
`endsSoonAfterTheLastClientLeft()`.


Verified: 8977584f3640
