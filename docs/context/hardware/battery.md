# Battery: page and readings

## What it does
Shows charge, power, health and cycles of each battery. Device kinds: `battery` (of the computer) and `battery-device` (in a mouse,
keyboard or headphones that the kernel knows). Batteries only BlueZ knows are on the Bluetooth page.

## Sources
- `core/collectors/power.cpp`: `PowerCollector`
- `core/metrics.def#battery`: the ids
- `app/qml/Hardware.qml#power`: what is on the page
- `app/qml/Hardware.qml#battery`: table "Processor use by app"

## On the page
Topics asked for: `power` and `processes`.

| Shown | Reading | Remarks |
|---|---|---|
| Graph "Charge" (percent) | `battery.charge` | the subtitle is `battery.state` |
| Graph "Power" (watts) | `battery.power` | not there when the battery does not report it |
| Card "Battery health" | `battery.health`, `battery.cycles`, `battery.technology`, maker | only known rows |
| Table | processor and graphics use of the apps | only for the computer's own battery. Linux does not measure power per program |

## Call stack
```
Sampler::sample -> PowerCollector::collect()
  for each /sys/class/power_supply/NAME with type "Battery": readUnsigned(), readScaled(), percentOf()
```

## Readings
| Reading | File | How |
|---|---|---|
| `battery.charge`, `battery.cycles` | `capacity`, `cycle_count` | |
| `battery.state` | `status` | as Linux writes it: Charging, Discharging, Full |
| `battery.power` | `power_now`, else `current_now` x `voltage_now` | / 1,000,000 |
| `battery.health` | `energy_full` / `energy_full_design`, else `charge_full` / `charge_full_design` | |
| `battery.voltage`, `battery.technology` | `voltage_now`, `technology` | "Unknown" counts as nothing |

## Rules
- Which kind: `scope` is "Device" for a battery in another thing.
- The sign of the power differs between drivers. The state says the direction, not the number.

## If something is wrong
| What you see | Look at |
|---|---|
| No page | no folder in `/sys/class/power_supply` with type Battery |
| Health above 100 % | some makers give a design value that is too low: it is what the battery says |
| Cycles 0 or missing | many batteries do not count |

## Tests
`test_collectors`: `battery()`.


Verified: 1aeca942249e
