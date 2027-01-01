# Blocks: what a hardware page is made of

## What it does
Each block is one file that shows one kind of content for any hardware. It gets `def`, its entry in `Hardware.qml`, and `page`, the
`DevicePage`. The comment at the top of each file explains its fields.

## Sources
- `app/qml/TilesBlock.qml`: large numbers in a row
- `app/qml/Tile.qml`: one of them, on the overview with a small graph
- `app/qml/BigValue.qml`: the number large, its unit small
- `app/qml/CardsBlock.qml`: cards with readings, two beside each other
- `app/qml/ReadingsCard.qml`: one such card
- `app/qml/ReadingsFold.qml`: a group of readings to unfold, in the panels at the side
- `app/qml/ReadingRows.qml`: the lines of a list of readings
- `app/qml/ReadingRow.qml`: one line, set in when it is a part of the one above; a click shows what it means and where it comes from
- `app/qml/ReadingValue.qml`: the value with its rules: private, protected, missing
- `app/qml/ShareBlock.qml`: one bar divided into parts that add up
- `app/qml/ThreadsBlock.qml`: many equal parts, each with a small graph
- `app/qml/DevicesBlock.qml`: a table of devices
- `app/qml/NoteBlock.qml`: an explanation

Elsewhere: `ChartsBlock.qml` in `window/graphs.md`, `ProgramsBlock.qml` in `processes/table-on-a-page.md`, `HealthBlock.qml` in
`hardware/drive-health.md`, `FansBlock.qml` in `hardware/sensors.md`, `UnlinkedBlock.qml` in `hardware/network.md`.

## Which block for what
| Content | Block | Model |
|---|---|---|
| up to five numbers that matter now | TilesBlock | `ReadingRef` each |
| numbers over time | ChartsBlock | `History` |
| facts and settings | CardsBlock | `ReadingListModel` |
| parts of a whole | ShareBlock | `ReadingRef` each; the parts must add up to `total` |
| 2 to 200 equal parts | ThreadsBlock | `DeviceListModel`; graphs only up to 64 |
| other devices, or parts of this one | DevicesBlock | `DeviceListModel`; first 10 rows, then "Show all" |
| programs | ProgramsBlock | `ProcessModel` |

## Call stack
```
DevicePage.qml -> Loader CardsBlock.qml -> ReadingsCard.qml -> ReadingListModel -> ReadingRows -> ReadingRow -> ReadingValue
                  Loader TilesBlock.qml -> ReadingRef -> Tile.qml -> BigValue.qml
                  Loader DevicesBlock.qml -> DeviceListModel -> cells[metric].text, .number -> Meter.qml or text
```

## How a value is shown (`ReadingValue.qml`)
| Status | Locked | Unlocked |
|---|---|---|
| 0 ok | the value; private ones "••••••" until the eye is clicked | the same |
| 1 waiting, 3 not reported, 4 failed | the words of `backend/units.md`, grey | the same |
| 2 needs administrator | a lock: a click asks for the password | "Not available" |

## Rules
- Cards beside each other are equally high.
- A card lists `metrics` in their order, then every other reading of its `sections`. A new reading therefore appears by itself.
- Numbers have a place wide enough for the longest one. A new value must not move the one beside it.
- Text from outside only in `PlainLabel` or `SmallLabel`.
- A text cut in a table of devices shows whole under the pointer, as plain text.
- Every column heading says under the pointer what it counts (`ColumnHeader.help`): for a reading the catalogue's words,
  else `help` in `Hardware.qml`. `app_states` fails on a heading without.
- In a narrow card the search field of a table stands below its heading.
- A table that is empty only because nothing is unlocked says so with `locked`; else `empty`.
- A new block: a file, its name in `app/CMakeLists.txt`, a comment with its fields, a line here. Only for a look no block has.

## If something is wrong
| What you see | Look at |
|---|---|
| Large number is cut or wraps | the expression in `BigValue.qml` that divides number and unit |
| A card is missing | no reading: `visible: readings.count > 0`; `onlyKnown` leaves out the unknown |
| The bar has a gap at the end | the parts do not add up to `total`: the collector |
| Columns are missing in a table | not enough room: the last ones go first |
| A row cannot be clicked | the entry has no `inspect: true` |

## Tests
`test_models`: `aTableOfDevices()`, `readingsBySection()`; `app_clicks`: `hardwareSearchKeepsTheTableInPlace()`;
`app_steady`: nothing moves, wraps or is made anew.


Verified: f4a4735ce003
