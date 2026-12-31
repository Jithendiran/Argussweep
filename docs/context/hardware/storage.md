# Storage: page and readings

## What it does
The page "Storage" shows one drive: how fast it reads and writes, how busy it is, its volumes, its health and the programs with
files open on it. Device kinds: `disk` (id `disk:sda`), `volume` (id `volume:MAJOR:MINOR`, part of its disk), `disk-sensor`
(further temperatures of a drive). Left out: loop devices, device mapper (`dm-`), and drives of size 0 (empty card readers).

## Sources
- `core/collectors/storage.cpp`: `StorageCollector`
- `core/metrics.def#disk`: ids of drives, those of the health card included
- `core/metrics.def#volume`: ids of volumes
- `app/qml/Hardware.qml#storage`: what is on the page
- `app/qml/Hardware.qml#disk`: table "Programs with files open on this drive"

The health card has a file of its own: `drive-health.md`.

## On the page
Topics asked for: `storage`, `health`, `cpu`, `memory`, and `processes`.

| Shown | Reading | Remarks |
|---|---|---|
| Tiles | `disk.busy`, `disk.read.rate`, `disk.write.rate`, `system.pressure.io` | the rates say "of up to" `link.speed.max`; the last one is of all drives |
| Graph "Drive throughput" (bytes/s) | `disk.read.rate`, `disk.write.rate` | "Read and written since startup" folds out: `disk.read.total`, `disk.write.total` |
| Graph "Drive active time" (percent) | `disk.busy` | share of time with a request in progress. Not how much of its speed is used |
| Note "Compressed swap" | | only for type `ram` (zram); such a drive has no table of programs |
| Cards | configuration and hardware | "Connection now" `link.speed`, "Connection at most" `link.speed.max` |
| Table "Mounted volumes" | `volume.label`, `volume.format`, `volume.total`, `volume.used`, `volume.free`, `volume.usage` | the bar gets a warning colour when full |
| Table of programs | open files per program (this drive); read and write (all drives) | Linux does not count bytes per program and drive. Written data reaches the drive some seconds later: `processes/all-processes.md` |

The overview's "System drive" is `volume.usage` of the volume named `/`.

## Call stack
```
Sampler::sample -> StorageCollector::collect(now)
  readMounts()     /proc/self/mountinfo -> the volumes on local drives
  for each /sys/block/NAME:
    readDisk()       stat -> CounterRate::update();  model, queue, removable;  udevField();  hwmonTemperature()
    appendSensors()  hwmon temp2 to temp9
    driveLinks()     the connection: NVMe, SATA or USB (not for zram)
    appendVolumes()  the volumes whose number is this disk, a partition of it, or a holder of one -> statvfs
  forgetMissing()  counters of drives that are gone
table:  ProcessTable::refreshDevices() -> countFile() -> the volume of each open file
```

## Readings
| Reading | From | How |
|---|---|---|
| `disk.read.rate`, `disk.write.rate` | `stat` columns 3 and 7 | sectors x 512, per second |
| `disk.read.total`, `disk.write.total` | the same | since the start |
| `disk.busy` | `stat` column 10 | busy milliseconds per second, at most 100 % |
| `disk.size`, `disk.block.logical`, `disk.block.physical` | `size`, `queue/` | |
| `disk.kind` | `queue/rotational`, name | "Memory" for zram, "Hard disk", "SSD" |
| `disk.bus` | the real path of `device`, or the name | USB, NVMe, SATA; else not reported |
| `link.speed`, `link.speed.max` | the connection of the drive | `connected-devices.md`, "Connection speeds" |
| `disk.model`, `disk.maker`, `disk.firmware` | `device/` | the maker "ATA" or a number is no company: left out |
| `disk.node`, `disk.removable`, `disk.partition_table` | name, `removable`, udev `ID_PART_TABLE_TYPE` | |
| `disk.temperature` | hwmon `temp1_input` of the drive | |
| `device.type` | | ram, usbdrive, nvme, harddisk, ssd: icon and name in `Hardware.looks` |
| `volume.used`, `volume.free`, `volume.total` | `statvfs` | blocks - bfree; bavail; blocks |
| `volume.usage` | | used / (used + free), as `df` does: what is reserved for root is not free |
| `volume.format`, `volume.device`, `volume.label` | mountinfo; udev `ID_FS_LABEL` | |

## Rules
- Never ask a network or FUSE folder for its size: it can hang. `readMounts()` takes only sources that begin with `/dev/`.
- One file system mounted twice is listed once, at its first place.

## If something is wrong
| What you see | Look at |
|---|---|
| A volume is missing | not on `/dev/`, or FUSE, or its number is not found below its disk: `appendVolumes()` |
| Encrypted or LVM volume missing | the `holders` folder of the partition: only one level is followed |
| Active time 100 %, speed low | normal for many small requests |
| Rates "Could not be read" | `/sys/block/NAME/stat` has fewer than 11 numbers |
| No temperature on a SATA drive | the kernel module `drivetemp` is not loaded |
| Used % differs | other programs count the reserved space |

## Tests
`test_collectors`: `storage()`; `test_processes`: `openFilesPerVolume()`.


Verified: b7da497158ce
