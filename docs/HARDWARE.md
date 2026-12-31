# Hardware coverage

Argussweep shows measurements and device properties only when the system reports them. Driver support varies by machine.

| Page | Identification and properties | Gaps to consider next |
|---|---|---|
| Processor | Model, processor packages, cores, threads, current and maximum speed, cache sizes | Hybrid core types |
| Linux kernel | Its processor time, memory by kind, interrupts, modules, version, start and protection | Time per driver |
| Memory | Use, distribution, pressure, swap; slots with configured and rated speeds, form factor, type, technology, maker and part number | ECC capability, and what programs read from RAM on processors other than AMD Zen 4, and where `perf_event_paranoid` is above 2 (Debian and Ubuntu as they come). The firmware data comes from udev, so a system whose udev does not publish it shows none. |
| Graphics | Adapter model, driver, reserved and shared memory capacity, PCI Express link, video BIOS, speed, temperature and power where reported | Broader driver coverage for Intel and NVIDIA, and per-process separation of reserved and shared memory |
| Storage | Model, drive type, connection, size, logical and physical block sizes, temperature, mounted volume formats; from UDisks2: firmware version, a health verdict and the full SMART or NVMe table | When each error happened, life left of SATA SSDs other than Crucial and Micron, and health of drives behind USB adapters UDisks2 cannot read |
| Network | Physical or virtual adapter, state, driver, link speed (the sending rate for Wi-Fi), largest packet size, and addresses | Wi-Fi signal quality |
| Bluetooth | Adapter state, version, traffic, services; paired devices with their profile, codec and battery where reported | Which program uses a device, signal strength |
| Fans and board | Fan speeds, and what the motherboard measures by itself; temperatures of other parts are on their own pages | Additional sensor types and labels for unfamiliar chips |
| Camera and sound | Cameras and PipeWire endpoints, including active apps where Linux exposes them | Camera resolution and sound formats on the current stream |
| Battery | Charge, state, power, health and cycles where reported | Battery manufacturer, design capacity and chemistry |
| Neural processor | Power state, time awake, driver and firmware, and the programs that have it open | Utilization, where drivers expose it |
| Connected devices | Displays, USB, Bluetooth, Thunderbolt, other inputs, drives, network adapters, cameras, sound devices, PCI, mainboard and firmware | More of the identification the design mockup shows: maker and product numbers, link now and at most and IOMMU group of PCI devices, resolution and refresh range of displays, address type of Bluetooth devices, sample rates of sound cards. Devices a driver does not enumerate, such as passive analog peripherals, cannot be listed reliably. |

## Power

Watts are shown only where the computer measures them. Nothing is estimated from use.

| Part | Watts | Where from |
|---|---|---|
| Processor | The whole chip, including built-in graphics | powercap (RAPL), read by the helper |
| Graphics | Yes, where the driver reports it. For built-in graphics it can be the whole chip again, so it must not be added to the processor's. | hwmon `power1` |
| Battery | Into or out of the battery | `power_supply` |
| Other sensors | Power sensors of the mainboard and of chips the app does not know, on the page Fans and board | hwmon `power*` |
| USB devices | No measurement: the most the device may take, in mA | `bMaxPower` |
| Neural processor | Not read. Some newer AMD chips report it in the graphics driver's `gpu_metrics`. | |
| Memory, drives, Bluetooth, fans | Not read: ordinary computers have no sensor for it. Fans report their speed. | |

The RAM properties follow [SMBIOS types 16 and 17](https://www.dmtf.org/sites/default/files/standards/documents/DSP0134_3.7.1.pdf). Bluetooth devices come from [BlueZ](https://bluez.readthedocs.io/en/latest/device-api/).

How to add a kind of hardware: [Adding hardware](ARCHITECTURE.md#adding-hardware).
