# Graphs: history, scale and drawing

## What it does
Every graph shows the last 10 seconds to 5 minutes of one or more readings with the same unit. The numbers are kept in memory only
while the app runs, one for each refresh interval, from the start on, whichever page is open. All graphs are drawn by one file, `Graph.qml`.

## Sources
- `app/history.cpp`: keeps the numbers with their time
- `app/history.h`: `History`
- `app/qml/Graph.qml`: scale, lines, area, value under the pointer
- `app/qml/ChartCard.qml`: a graph with title, names of the lines and the value of now
- `app/qml/ChartsBlock.qml`: the graphs of a hardware page, beside each other
- `app/qml/MoreReadings.qml`: readings to unfold below a graph or list

Which reading each graph shows is in the file of its hardware, such as `hardware/processor.md`.

## Call stack
```
MonitorSource::devicesChanged -> History::record -> History::append for every number with status "ok" -> finishFrame -> changed()
what is read for them         -> Session::applyTopics: all hardware, always
the helper's cpu.power        -> Session::refreshHardware -> History::recordPackagePower
Hardware.qml {type: "ChartsBlock", charts: [...]} -> ChartsBlock.qml -> ChartCard.qml -> Graph.qml
History::changed -> Graph.advance() -> refresh() -> History::samples(device, metric, seconds): points (age in ms, value), oldest first
  -> xAt(age), yAt(value) -> line(): a smooth path -> Shape, clipped to the graph's area
```

## How a graph is drawn
| Part | Rule |
|---|---|
| across | `xAt()`: by the real age of the point, not by its number. A longer interval gives fewer points, not another scale |
| movement | `advance()`: the lines and areas flow left at an even speed (`slide`), one reading behind, so the newest value slides in from the right. The width then stands for one reading less than is kept (`spanMs`). With the desktop's animations off they step once for each reading |
| up | `ceiling`. Percent: always 100. With `zoom: true`: the first of 5, 10, 20, 50, 100 that is 5 % above the highest point. Other units: the next round number, `niceCeiling()` in `backend/units.md`. The bottom is always 0 |
| line | `line()`: a smooth curve through every value (monotone cubic). It never swings above or below the values beside it |
| area | below the first line only: areas on each other would hide lines |
| colour | `Tones.of(tone)`, see `window/look.md` |
| under the pointer | `hint`: the nearest point, the values of all lines and its age |
| axis | values and times at the side: only in cards. Tiles and threads have a small graph without them |

`ChartCard.qml`: with one line the value of now stands at the right; with several lines each has its name and, with `values: true`, a
large number. A line with `note` (a small text under the value, such as "of up to 7.9 GB/s") shows it under the value; `note` may be a function of the page. `optional: true`: no card when the reading is "not reported" (status 3). "No readings collected": there is no value
and there was none in this time; `unanswered` says instead why, when the reading could not be read at all (status 4).

## What is kept
- Only numbers with status "ok". A missing value is a gap, never 0.
- One number for each refresh interval. A reading that comes sooner moves the newest number instead of adding one.
- As long as the setting "Graph history" says (`historySeconds`), and never more numbers than fit in it: 31 for one
  minute at 2 seconds. A longer setting takes more memory; nothing else does.
- A change of page, tab or a hidden window loses nothing. Only after more than 15 seconds without any reading
  (`kMaxRateGapSeconds`), such as after sleep, a graph starts again: a line across the gap would be a guess.
- Nothing for the kinds in `kNoGraph` (services, kernel modules and records, drive values, PCI, USB).

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| graph of a page | `charts` of a `ChartsBlock` in `app/qml/Hardware.qml` | title, unit, and a line for each reading with its tone |
| graph of the overview | `lines` of a `Tile` in `app/qml/OverviewPage.qml` | the same, small |
| its numbers | `History::record()` | every number that arrives, by itself, for every device |
| kinds without a graph | `kNoGraph` in `app/history.cpp` | saves memory |
| longest time | `kMaxHistorySeconds` in `app/settings.h` | 300 seconds; the user chooses up to this |

## If something is wrong
| What you see | Look at |
|---|---|
| The graph is empty, the number beside it is there | needs two points; then: is the reading a number? `History::append()` takes no text |
| It starts anew | no reading for 15 seconds: the computer slept, or the service did not answer |
| Line is flat at the bottom | the scale is too large: use `zoom` for small percentages |
| Scale jumps | the highest point left the graph; the steps of `niceCeiling()` |
| One line of several is missing | wrong `metric` or `device` in its entry of `Hardware.qml`; `argussweepctl devices TOPIC` shows the ids |
| Colours are the same | two lines with the same `tone` |
| Uses much processor time | more than 64 small graphs are not drawn (`ThreadsBlock.qml`); a longer refresh interval |

## Tests
`test_models`: `historyUsesElapsedTime()`, `historyKeepsAFixedNumberOfValues()`; `test_format`: `roundTopsOfGraphs()`; `app_steady`; pictures of `app_tour`.


Verified: 9418005732a1
