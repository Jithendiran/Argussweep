# Drive health: card, details and verdict

## What it does
Shows what a drive says about its own state, and Argussweep's verdict in one sentence: "Good", "Watch: … Keep a backup." or
"Back up now: …". The service asks UDisks2 (system bus), which has asked the drive as root. Nothing is written to the drive.
Device kinds: `drive-health` (id `health:sda`) and `drive-value` (one line of the drive's own table).

## Sources
- `service/drive_health.cpp`: asks UDisks2 and keeps the answers
- `service/drive_health.h`: the class `DriveHealth`
- `core/collectors/drive_health.cpp`: verdict and readings; no bus in it, so it is tested alone
- `app/qml/HealthBlock.qml`: the card on the page Storage
- `app/qml/DrivePanel.qml`: "All values…" at the side

The ids are the `disk.` lines of `core/metrics.def`, stamped with `hardware/storage.md`.

## On the page
| Shown | Reading |
|---|---|
| Sentence, coloured by `disk.health_level` (0 green, 1 orange, 2 red) | `disk.health` |
| Rows of the card (`Hardware.healthMetrics`) | `disk.uncorrectable`, `disk.reallocated`, `disk.pending`, `disk.media_errors`, `disk.life_left`, `disk.spare`, `disk.unsafe_shutdowns`, `disk.temperature`, `disk.power_on`, `disk.power_cycles` |
| Side, "Needs attention" | those of the error counts that are above 0, except `disk.cable_errors` |
| Side, "Use" | also `disk.life.written`, `disk.life.read`, `disk.selftest` |
| Side, "Every value the drive reports" | `disk.raw.count`, `disk.raw.time`, `disk.raw.temperature`, `disk.raw.bytes` with `disk.raw.score` and `disk.raw.limit` |

## Call stack
```
DriveHealth::DriveHealth() -> ask()        at the start of the service, then every 60 s while topic "health" is wanted
  ask()     -> system bus, GetManagedObjects of UDisks2, does not wait
  listed()  -> readProperties(), smartOf() for each drive -> asks each drive's SmartGetAttributes
  ataDetails()  -> values -> countAtaValues()          nvmeDetails() -> life, spare, errors, bytes
Sampler::sample -> DriveHealth::collect(now) -> driveHealth() -> judge() -> words()      and driveValues()
```
`collect()` always returns the last answers at once. `DriveHealth::rest()` closes the bus but keeps them.

## The verdict
`judge()` takes the first line that applies:

| Order | Condition | Verdict |
|---|---|---|
| 1 | the drive says it is failing | Back up now |
| 2 | an NVMe warning other than "temperature" | Back up now |
| 3 | life left below 10 % | Back up now |
| 4 | uncorrectable reads, 5 pending or unreadable sectors, 6 reallocated sectors, 7 data errors: any above 0 | Watch |
| 8 | too hot; 9 life left up to 20 %; 10 a value past its limit; 11 bad sectors | Watch |
| 12 | none | Good |

ATA numbers used by `countAtaValues()`: 5 `disk.reallocated`, 12 `disk.power_cycles`, 187 `disk.uncorrectable`, 197 `disk.pending`,
198 `disk.unreadable`, 199 `disk.cable_errors`, 202 `disk.life_left` (Crucial and Micron only: other makers use it for something else).

## Rules
- Cable errors never change the verdict: they say nothing against the drive.
- A new number of a maker counts only with the maker's document, and with a model check like that for 202.

## If something is wrong
| What you see | Look at |
|---|---|
| No card | UDisks2 is not installed, or the drive has no SMART or it is switched off; many USB cases hide it |
| Card says "Measuring…" | UDisks2 has not read the drive yet (`SmartUpdated` is 0) |
| Values are old | UDisks2 asks the drives about every 10 minutes; `udisksctl dump` shows what it knows |
| Wrong verdict | compare the drive's table with the order above, then `driveHealthVerdicts()` |

## Tests
`test_collectors`: `driveHealthVerdicts()`, `theTableOfASataDrive()`; `app_clicks`: `aDriveSaysMore()`.


Verified: 066809ad3a0d
