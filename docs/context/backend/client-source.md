# The client library: how a window gets the readings

## What it does
Turns the D-Bus interface of the service into Qt types. The window knows only the interface `MonitorSource`; `DBusSource` is the
real one, tests give another one with fixed values. Nothing here ever blocks. Any Qt program can use this library as it is.

## Sources
- `client/monitor_source.h`: `MonitorSource`, `ProcessAccess`, `SourceError`, `Answer`
- `client/dbus_source.cpp`: `DBusSource`, that interface over D-Bus
- `client/dbus_source.h`: its class
- `client/dbus_calls.h`: `callAsync()`, `errorFrom()`, `tableFrom()`: one call, shared with `backend/admin-access.md`
- `client/types.cpp`: reads one device, process or reading from a message
- `client/types.h`: `Device`, `Reading`, `Process`, `MetricInfo`, `readArray()`

## Call stack
```
Session::applyTopics -> DBusSource::want(topics, interval)
  no topics -> Unsubscribe
  topics    -> DBusSource::subscribe -> loadCatalogue (once) and Subscribe      D-Bus starts the service here
service: signal Sampled -> DBusSource::onSampled -> DBusSource::fetch
  GetDevices   -> readArray<Device>  -> devicesChanged     GetProcesses -> readArray<Process> -> processesChanged
  all answered -> setState(Live), setSettled(true)
service gone, or Subscribe failed -> DBusSource::lost -> state Unavailable -> tries again after 0.5 s, then 1, 2 ... 15 s
```

## The states
| | Means | The window shows |
|---|---|---|
| Connecting | no answer yet | loading |
| Live | answers come | the page |
| Unavailable | the service went away or did not answer in 5 seconds | the banner "does not answer" |

`settled()` is false until each wanted topic was answered once. Before that, "not there" means nothing: a page shows loading.

## Rules
- Each change of topics raises `m_generation`; an answer to an older question is dropped. Without this, a page would show the
  readings of the page before.
- While answers are on their way (`m_pending`), further `Sampled` signals are skipped. A slow window never gets a queue.
- `readArray()` compares the signature first (`kSignature`). A wrong answer gives an empty list, never a crash. A changed message
  needs the same change in `bus/wire.cpp`, here and in `docs/API.md`: `backend/messages.md`.
- `Answer` is dropped when its context object is deleted first.
- Numbers stay in base units here. Text is made in `backend/units.md`.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| question a window can ask | `MonitorSource` or `ProcessAccess` in `client/monitor_source.h` | the question, without D-Bus |
| | `client/dbus_source.cpp` | asked at the service |
| | `client/admin_access.cpp` | asked at the helper, for those of `ProcessAccess` |
| | `FakeSource` in `tests/test_models.cpp` | the answer in tests of the window |
| wait for an answer | `kTimeoutMs` in `client/dbus_source.cpp` | 5 seconds |
| wait before it tries again | `kFirstRetryMs`, `kLastRetryMs` in `client/dbus_source.cpp` | from 0.5 to 15 seconds |

## If something is wrong
| What you see | Look at |
|---|---|
| Banner "The monitor service does not answer" | `DBusSource::lost()`; then `systemctl --user status argussweepd` and `backend/monitor-service.md` |
| Page stays at loading | `settled()`: one topic got no answer; or a "-status" device says "waiting" (`window/session.md`) |
| Page is empty although the service has values | the signature differs: service and window of different versions |
| Everything named by its id | the catalogue is missing: `DBusSource::loadCatalogue()` |

## Tests
`test_bus`: `everyTopic()`, `changingTopicsDropsOldAnswers()`, `aNewTopicIsLoadingUntilItIsAnswered()`, `comesBackAfterACrash()`;
`test_hostile`: `wrongReplies()`.


Verified: df8a0f50271b
