# Fans and board: page and readings

## What it does
Reads every measuring chip Linux knows (hwmon): temperatures, fans, power, voltages. Device kinds: `sensor` (of the mainboard, or of
an unknown chip), `part-sensor` (of a known part such as a memory module or drive) and `sensor-chip` (the group they belong to).
The page "Fans and board" shows only kind `sensor`. The others are used by other pages.

## Sources
- `core/collectors/sensors.cpp`: `SensorsCollector`
- `core/metrics.def#sensor`: the ids
- `app/qml/Hardware.qml#sensors`: what is on the page
- `app/qml/FansBlock.qml`: a tile for each fan, one graph for all

## On the page
| Shown | Reading |
|---|---|
| One tile for each fan | `sensor.fan` |
| Graph "Fan speed" (rpm) | `sensor.fan` of the first five fans: there are five colours |
| Table "Motherboard sensors" | the main value of each `sensor` |

## Call stack
```
Sampler::sample -> SensorsCollector::collect()
  for each /sys/class/hwmon/hwmonN: name -> placeOfChip() -> sorted by the list kChips
     appendChannel() for each file: tempN_input, fanN_input, powerN_average or _input, inN_input -> readScaled()
     nameOfLabel() -> what the chip's short label stands for
page: DeviceListModel (kinds sensor, mainMetric sensor.fan) -> FansBlock.collect() -> Graph.lines
```

## Readings
| Reading | File | Scale |
|---|---|---|
| `sensor.temperature` | `tempN_input` | / 1000 |
| `sensor.fan` | `fanN_input` | turns per minute |
| `sensor.power` | `powerN_average`, else `powerN_input` | / 1,000,000 |
| `sensor.voltage` | `inN_input` | / 1000 |

The table `kChannels` in `core/collectors/sensors.cpp` holds these lines: begin and end of the file's name, reading, scale.
`appendChannel()` makes one device with one reading from each file that fits. Each reading is a line in `core/metrics.def`:
`backend/readings-and-topics.md`.

Names: the chip's name from `kChips` (or the driver's), a number when there are several of it, and the label from `kLabels`.

## Rules
- The id has the driver's name in it, because the number of hwmon can change at every start.
- `FansBlock` makes its lines anew only when the number of fans changes, never for a new speed.

## If something is wrong
| What you see | Look at |
|---|---|
| No page | no `sensor`: the board's driver (such as nct6775) is not loaded |
| A part's sensor is on the board's page | its driver is missing in `kChips` |
| A fan with 0 | it stands still, or nothing is connected: the chip does not say which |
| Strange voltage | boards scale some inputs; Linux gives the raw value |

## Tests
`test_collectors`: `aSensorSaysWhatItMeasures()`, `sensorsAreNamedAndOrdered()`.


Verified: fc25c75f0235
