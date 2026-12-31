# Models: from readings to rows, without a flicker

## What it does
Four small models serve every kind of hardware: a list of devices, a list of readings, one device, one reading. When new readings
arrive they compare, and report only what is different. A page is therefore never drawn anew: a number changes in its place.

## Sources
- `app/device_models.cpp`: the four models
- `app/device_models.h`: their properties
- `app/list_sync.h`: `SyncedListModel`, the base of every list model

## The four
| QML type | Gives | Choose with |
|---|---|---|
| `DeviceListModel` | one row for each device | `kinds` (also the order), `types`, `excludedTypes`, `parentDevice`, `mainMetric`, `search`, `sortMetric`, `descending` |
| `ReadingListModel` | one row for each reading of a device | `deviceId`; `metrics` in this order, then all others of the `sections`; `hidden`; `onlyKnown`. A speed with a reading `ID.kind` is written "kind, number" |
| `DeviceRef` | one device: id, name, kind, type | an id; `first:gpu,npu`: the first of these kinds, a connected network adapter before others; `named:volume:/`: by kind and name |
| `ReadingRef` | one value: text, number, status, label, help | `device` and `metric` |

## Call stack
```
Session::devicesChanged
  DeviceListModel::update   -> wanted() for each device -> order() -> sync()
  ReadingListModel::update  -> the readings named, then those of the sections -> sync()
  DeviceRef::update, ReadingRef::update -> compare -> changed() only when something is different
SyncedListModel::sync(wanted): rows that are gone are removed, others moved or inserted one by one,
  then dataChanged for the runs of rows with other values
view -> data(role) -> shownText() -> formatReading(): backend/units.md
```

## What the rows show
- `mainValue`: the first reading of the device that is meant for people. Its order comes from the collector.
- `cells`: every public reading by its id, as text and number, for `DevicesBlock.qml`.
- `summary`: the other readings in one line.
- Section "internal" (such as `device.type`) is never shown: it chooses an icon.
- Private readings are never in a list, search or summary (`isPublic()`). Only `ReadingValue.qml` shows one, after a click.
- Sorting: rows without a value are always last; equal ones by name.
- `net.link_speed` says "Not connected" instead of "Not reported" when the adapter has no connection.
- A reading that was named but is not there: "waiting" without the device, "not reported" with it. `onlyKnown` leaves it out.

## Rules
- Never call `beginResetModel`. Never bind `model:` to an array made from readings: every row would be made anew.
- Ids of rows must be unique, or `sync()` mixes them up.
- A new option: a setter that uses `choose()`, so that nothing is done when the value is the same.

## If something is wrong
| What you see | Look at |
|---|---|
| A row is missing | `DeviceListModel::wanted()`: kind, type, parent, or the first reading is not `mainMetric` |
| Rows jump or lose the scroll position | the id of a row changes from reading to reading: the collector |
| A value does not change | `ReadingRef::update()` compares text and number: the reading itself is the same |
| Label is an id such as "cpu.usage" | no line for it in `core/metrics.def`, or an older service answers |
| A new reading appears nowhere | its section is not in the `sections` of a card in `Hardware.qml` |
| Icon wrong | the code in `device.type`, then `Hardware.looks`: `window/look.md` |

## Tests
`test_models`: `onlyWhatChangesIsReported()`, `aMissingValueIsNeverZero()`, `devicesAreFoundByWhatTheyAre()`, `aTableOfDevices()`,
`readingsBySection()`. `app_steady` looks at the real window while readings arrive.


Verified: 38595d09689a
