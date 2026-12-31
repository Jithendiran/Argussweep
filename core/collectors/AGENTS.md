# collectors: one reader for each kind of hardware
Rules for the whole repository: /AGENTS.md. Read it first.
Each kind of hardware from the graph to the kernel file: `docs/context/hardware/`.
## How it works
Each file implements `Collector` for one topic and has one function, `makeNAMECollector`, that `hardware.def` lists.
`collect()` returns devices; a part the computer does not have gives no device, and that is no error. `rest()` lets
connections go when nobody looks. How to add one: `docs/ARCHITECTURE.md`, "Adding hardware".
## Files
- `hardware.def`: the list of all readers
- `collectors.h`: makes them, and the pure functions tests call directly
- `common`: small pieces several readers share, such as `appendIdentity`
- `link.h`, `link.cpp`: how fast a connection can carry data (PCI Express, SATA, USB, Thunderbolt, drives); `appendLinks()` adds the readings
- `cpu.cpp`: processor and its threads
- `cpu_times`: shares of processor time from two readings
- `memory.cpp`: memory in parts that add up, and swap
- `memory_modules.cpp`: slots and modules, from udev's copy of the firmware's table
- `gpu.cpp`: graphics
- `npu.cpp`: neural processor
- `storage.cpp`: drives and volumes
- `drive_health.cpp`: judges what a drive says about itself; the service does the asking
- `network.cpp`: adapters
- `sensors.cpp`: temperatures, fans, voltages, and chips without any
- `power.cpp`: batteries
- `usb.cpp`: USB devices
- `connected.cpp`: displays, PCI, Thunderbolt, input devices, mainboard and firmware
- `kernel.cpp`: Linux' own time, memory and modules
- `interrupts`: which devices interrupt the processor most
- `system.cpp`: version, start and protection of Linux
- `privileged`: what only root may read; used by the helper alone
## Do not
- Do not wake a sleeping device to read it, and do not write to any.
- Do not guess: a value the driver does not give is `Status::Unsupported`.
## Done when
`test_collectors` compares each value with sample files, also for the case that a file is missing.
## Traps
- udev's entry `+dmi:id` holds `E:MEMORY_DEVICE_n_KEY=value`; an empty slot has `PRESENT=0`.
- `idle` and `iowait` in /proc/stat can go back a little: that counts as nothing, never as a huge number.
Verified: daf07bf63622
