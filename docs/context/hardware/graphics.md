# Graphics: page and readings

## What it does
The page "Graphics" shows one graphics device: how busy it is, temperature, power, its two kinds of memory, and the programs using
it. Device kind `gpu`, id `gpu:cardN`. A card that sleeps is never woken up. Only some drivers report a usage: AMD's does.

## Sources
- `core/collectors/gpu.cpp`: `GpuCollector`
- `core/metrics.def#gpu`: the ids
- `app/qml/Hardware.qml#gpu`: page and table

## On the page
Topics asked for: `gpu` and `processes`. The sidebar has the page only when there is a `gpu`.

| Shown | Reading | Remarks |
|---|---|---|
| Tiles | `gpu.usage`, `gpu.temperature`, `gpu.power`, `gpu.shared.used` | power says "Can include the whole chip" when `gpu.voltage.northbridge` has a value: only built-in graphics have that |
| Graph "Graphics activity" (percent) | `gpu.usage`, `gpu.usage.video` | |
| Graph "Reserved memory in use" (bytes) | `gpu.vram.used`, of `gpu.vram.total` | the card's own memory |
| Graph "Shared memory in use" (bytes) | `gpu.shared.used`, of `gpu.shared.total` | normal memory the card borrows (GTT) |
| Card "Operating configuration" | driver, module, `gpu.frequency`, `link.speed`, voltages | "PCIe 4.0 x16, 31.5 GB/s" |
| Card "Graphics hardware" | section hardware, such as `gpu.vbios` and `link.speed.max` | |
| Table "Apps using this graphics device" | per process | `byDevice`: only programs that use the chosen card. Graphics memory per program in three columns, "Reserved", "Shared" and "Total". Last line: "All" `gpu.usage`, `gpu.vram.used`, `gpu.shared.used` and their sum. No bandwidth: AMD's table `gpu_metrics` (version 2.1) and `fdinfo` have none, and the memory controller's counters are wrong in ordinary use (`processes/memory-reads.md`) |

## Call stack
```
Sampler::sample -> GpuCollector::collect
  for each /sys/class/drm/cardN:  power/runtime_status "suspended"? -> usage 0, the rest "waiting", nothing else is read
  hwmonFolder() -> sensors of this card      name() -> readName() -> amdGraphicsName(), else pciName()   (once per card)
  appendIdentity() -> driver, module, place     appendLinks(pcieLinks()) -> link speeds, also for a sleeping card
table:  ProcessTable::readGraphics() -> /proc/PID/fdinfo   (processes/all-processes.md)
```

## Readings
All below `/sys/class/drm/cardN/device`.

| Reading | File | Scale |
|---|---|---|
| `gpu.usage`, `gpu.usage.video` | `gpu_busy_percent`, `vcn_busy_percent` | percent |
| `gpu.vram.used`, `gpu.vram.total` | `mem_info_vram_used`, `mem_info_vram_total` | bytes |
| `gpu.shared.used`, `gpu.shared.total` | `mem_info_gtt_used`, `mem_info_gtt_total` | bytes |
| `gpu.frequency`, `gpu.temperature` | hwmon `freq1_input`, `temp1_input` | hertz, / 1000 |
| `gpu.power` | hwmon `power1_average`, else `power1_input` | / 1,000,000 |
| `gpu.voltage`, `gpu.voltage.northbridge` | hwmon `in0` labelled vddgfx, `in1` labelled vddnb | the label decides |
| `gpu.link` | `current_link_speed`, `current_link_width` | text; "Unknown" counts as nothing. Not on the page |
| `link.speed`, `link.speed.max` | the same files and `max_link_*` | `connected-devices.md`, "Connection speeds". Linux does not count the data moving over it |
| `gpu.vbios` | `vbios_version` | text |

A program's two parts come from the names in `fdinfo`: "vram" (AMD), "local" and "stolen" (Intel) are reserved, all else
("gtt", "system") is shared: `isReservedMemory()` in `core/process/table.cpp`. The parts of all programs need not add up to
the card's: memory that programs share counts for each.

## Rules
- Before any other file, look at `power/runtime_status`: reading a sleeping card wakes it.
- A driver without a file gives "Not reported". Never fill in 0.

## If something is wrong
| What you see | Look at |
|---|---|
| "Not reported" for the usage | the driver has no `gpu_busy_percent` (Intel, NVIDIA): it is right |
| Usage 0 and "Measuring…" beside it | the card sleeps |
| Name is a chip's code name | no line for it in `amdgpu.ids`, no name in brackets in `pci.ids`: `backend/base.md` |
| A program is missing in the table | another user's: Unlock; else the driver gives no `drm-client-id` in `fdinfo` |
| Card missing | its folder must be `cardN`; `cardN-HDMI-A-1` is a socket |

## Tests
`test_collectors`: `graphicsWithoutDriverSupport()`, `graphicsHaveTheNameOnTheBox()`, `sleepingGraphicsAreNotWoken()`;
`test_processes`: `graphicsUse()`.


Verified: f72d50758191
