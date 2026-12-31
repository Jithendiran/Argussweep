# Neural processor: page and readings

## What it does
The page "Neural processor" shows whether the NPU is awake, for how long it was, its firmware, and which programs have it open.
Device kind `npu`, id `npu:accelN`. No driver tells how busy it is, so the usage is always "Not reported".

## Sources
- `core/collectors/npu.cpp`: `NpuCollector`
- `core/metrics.def#npu`: the ids
- `app/qml/Hardware.qml#npu`: page and table

## On the page
Topics asked for: `npu` and `processes`.

| Shown | Reading |
|---|---|
| Tiles | `npu.state`, `npu.active_time`, `npu.usage` (note: "The driver reports time awake only") |
| Card "Driver and firmware" | `npu.firmware`, driver, module, place, `link.speed`, `link.speed.max` |
| Table "Programs with the neural processor open" | processes with the flag `kFlagUsesNpu`: an open file below `/dev/accel/` |

## Call stack
```
Sampler::sample -> NpuCollector::collect
  for each /sys/class/accel/accelN:  pciName() once,  readLine() of three files,  appendIdentity(),  appendLinks(pcieLinks())
table:  ProcessTable::refreshDevices() sets the flag -> ProcessModel::matches (filter UsesNpu)
```

## Readings
| Reading | File below `device/` | How |
|---|---|---|
| `npu.state` | `power/runtime_status` | suspended = "Asleep", active = "Awake" |
| `npu.active_time` | `power/runtime_active_time` | milliseconds / 1000 |
| `npu.usage` | none | always `Status::Unsupported` |
| `npu.firmware` | `fw_version` | text |
| `link.speed`, `link.speed.max` | the PCI Express link | not reported while it sleeps: `connected-devices.md` |

## Rules
- Read only files that do not wake it up.
- When a driver begins to report a usage, read it here; tile and table need no change.

## If something is wrong
| What you see | Look at |
|---|---|
| No page | `/sys/class/accel` is empty: the driver is not loaded |
| Nobody in the table | another user's program: Unlock |

## Tests
None of its own yet. `test_collectors`: `everyKindOfHardwareSaysWhoControlsIt()` covers driver, module and place, which every reader takes from the same function.


Verified: eeca5580f206
