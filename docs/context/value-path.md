# The way of a value: from a file of Linux to the screen

## What it does
Every reading goes the same way, whatever it is. Read this once; the other files name only what is special about their part.

## Sources
- `core/sampler.cpp`: runs the readers that are wanted
- `core/sampler.h`: its interface, and `TopicTiming`
- `core/collector.h`: `Collector`, `Device`, `SystemPaths`

The other steps are explained in: `backend/monitor-service.md`, `backend/client-source.md`, `window/session.md`,
`window/models.md`, `window/graphs.md`.

## Call stack
```
 1 Main.qml open(page)                 the page is put in the window
 2 DevicePage.topics -> Session.topics -> Session::setTopics -> Session::applyTopics
 3 DBusSource::want -> DBusSource::subscribe                        D-Bus call Subscribe(interval, topics)
 ---- process argussweepd ----
 4 MonitorService::handle -> MonitorService::subscribe -> Subscriptions::set -> MonitorService::subscriptionsChanged
 5 MonitorService::startTimer ... MonitorService::onTimer -> MonitorService::sampleNow
 6 Sampler::sample -> Sampler::timed -> Collector::collect(now)     one class for each kind of hardware
                                     -> ProcessTable::scan(now)     topic "processes"; "memory-reads" adds a figure to each
 7 D-Bus signal Sampled(number), to the subscribers only
 ---- process argussweep ----
 8 DBusSource::onSampled -> DBusSource::fetch                       D-Bus calls GetDevices, GetProcesses
 9    MonitorService::getDevices -> wire::append                    (in the service)
10 readArray<Device> -> signal devicesChanged
11 History::record                      one point for every number, for the graphs
   Session::mergeDevices                adds what the helper knows -> signal Session.devicesChanged
12 ReadingRef::update, DeviceListModel::update, ReadingListModel::update, DeviceRef::update
13 only what is different is reported to QML -> a label or a graph changes
```
Processes: step 10 emits processesChanged -> `Session::refreshProcesses()` -> `ProcessModel::update()`.

## Data types
| Type | Fields |
|---|---|
| `Device` | id ("disk:sda", stays the same), kind ("disk"), parent (id or empty), name, readings |
| `Reading` | metric, status, value (number or text) in base units: bytes, hertz, seconds, degrees Celsius |
| `ProcessSample` | see `processes/all-processes.md` |

| Status | Number on D-Bus | Text in the window | When |
|---|---|---|---|
| `Status::Ok` | 0 | the value | |
| `Status::Waiting` | 1 | Measuring… | a rate needs a second reading, or another daemon has not answered |
| `Status::NeedsAdmin` | 2 | Needs administrator access | Linux refused |
| `Status::Unsupported` | 3 | Not reported | the driver or hardware does not give it |
| `Status::Failed` | 4 | Could not be read | |

## Times
- Interval: 500 to 10,000 ms, normally 1,000. The fastest client decides. The next reading is counted from the end of the last.
- Rates need two readings less than 15 seconds apart (`kMaxRateGapSeconds`).
- Topic left out: `Collector::rest()` is called and its devices are forgotten.

## Rules
- A value that is missing has a status. It is never 0.
- `Sampler` keeps the last result, so two windows cause one reading.
- No thread and no lock anywhere on this way.

## If something is wrong
Find the half first: `argussweepctl --raw devices TOPIC` uses the same service and client library, without a window.

| What you see | Look at |
|---|---|
| `argussweepctl` is wrong too | the reader of that part: `by-source.md` |
| `argussweepctl` is right, window wrong | `window/models.md` for lists and values, `window/graphs.md` for graphs |
| Nothing arrives at all | `backend/client-source.md`, then `backend/monitor-service.md` |
| Values of a page stop | the window is hidden, or the topic is not in the page's list |
| Service slow | `argussweepctl diagnostics`: time for each topic |

## Tests
`test_collectors`: `samplerReadsOnlyWhatIsWanted()`; `test_bus`: `everyTopic()`, `changingTopicsDropsOldAnswers()`.


Verified: be2696d898f8
