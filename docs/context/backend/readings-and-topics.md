# The catalogue: readings, topics, constants

## What it does
Three tables are written once; enums, public names, the answer to `Describe`, labels, help texts and the list of readers are made
from them by the compiler.

## Sources
- `core/metrics.def#rest`: every reading: C++ name, id, label, unit, access, section, source, explanation
- `core/metrics.h`: `Reading`, `Status`, `Unit`, `Access`, `Section`, `MetricInfo`
- `core/metrics.cpp`: the catalogue and the public names of the enums
- `core/topics.def`: every topic
- `core/topics.h`: `Topic`, `TopicSet`
- `core/topics.cpp`: names of topics
- `core/collectors/hardware.def`: every hardware reader
- `core/collectors/collectors.h`: the functions that make the readers, and pure functions tests call
- `core/constants.h`: limits and times that several files share

## How it is made
```
metrics.def -> enum MetricId           (metrics.h)
            -> kCatalogue               (metrics.cpp)  -> metricCatalogue(), metricInfo()
               -> wire::appendCatalogue -> D-Bus Describe -> DBusSource::loadCatalogue -> labels in the window
topics.def  -> enum Topic, kTopicCount, topicName(), topicFromName()
hardware.def -> makeHardwareCollectors() (core/collectors/common.cpp)
```

## What the columns do
| Column | Effect |
|---|---|
| id | public, part of the D-Bus interface. Two equal ids stop the compiler (`idsAreUnique()`) |
| label, explanation | text and tooltip in the window |
| unit | how `formatReading()` writes it. The service always sends the base unit |
| access | anyone; private: hidden until a click; admin: from the helper only |
| section | in which card or fold it appears by itself: live, total, configuration, hardware, health, process. internal: never shown |
| source | the file of Linux, in the tooltip |

How a reading is made: `Reading::number()`, `Reading::text()`, `Reading::missing()`, and `Reading::maybe()` / `Reading::maybeText()`,
which turn "nothing" into a status (normally "Not reported").

## Constants
| Name | Value | Used for |
|---|---|---|
| `kMinIntervalMs`, `kDefaultIntervalMs`, `kMaxIntervalMs` | 500, 1,000, 10,000 | how often is read |
| `kMaxRateGapSeconds` | 15 | older readings give no rate |
| `kSmallFileLimit`, `kLargeFileLimit` | 64 KiB, 1 MiB | the most that is read of a file |
| `kMaxProcesses`, `kMaxListRows`, `kMaxTextLength` | 32,768, 2,000, 4,096 | |
| `kIdentityRefreshSamples`, `kOpenFilesRefreshSamples` | 10, 5 | what rarely changes about a process is read every so many samples |

## Rules
- Never rename or reuse an id. Add new ones anywhere in the table.
- At most 32 topics fit into `TopicSet`; the compiler says so.
- Each reading is named in the context file of its hardware.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| reading | a line in `core/metrics.def` | id, label, unit, section, source, explanation. The enum, D-Bus and the labels come from it |
| | `collect()` of its reader, in `core/collectors/` or `service/` | its value, or the status that says why there is none |
| | `app/qml/Hardware.qml` | its place on a page, only if it has a fixed one. Else its section puts it into a card |
| | `tests/test_collectors.cpp` | sample files, and the value they must give |
| topic | a line in `core/topics.def` | its public name |
| | `topic()` of one `Collector` | who reads it. Exceptions: `processes` and `memory-reads`, read in `Sampler::sample()` |
| | `core/collectors/hardware.def`, or `service/main.cpp` | makes the reader. Hardware is in the first; who asks another daemon is in the second |
| | `kAlwaysRead` in `app/session.cpp`, or the `topics` of a page | when the window asks for it |
| | `docs/API.md` | its name and its kinds of devices |

## If something is wrong
| What you see | Look at |
|---|---|
| Wrong label or explanation | the line in `core/metrics.def` |
| Shown as id instead of a label | the catalogue has not arrived: `DBusSource::loadCatalogue()` |
| Appears in the wrong card | its section, or it is named in `Hardware.qml` |
| Appears nowhere | section internal, or no card asks for its section |

## Tests
`test_subscriptions`: `topicNames()`; `test_bus`: `everyTopic()` compares ids with the catalogue.


Verified: 71b4d7ba1085
