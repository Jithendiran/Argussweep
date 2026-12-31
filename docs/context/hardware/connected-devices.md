# Connected devices: page and readings

## What it does
One list of everything plugged in or built in, by kind. A click opens all that is known about a device at the side.
Two readers belong to this page alone: USB, and "connected" (displays, PCI, Thunderbolt, input devices, buttons, mainboard and
firmware). Drives, adapters, Bluetooth, cameras, sound and the NPU come from their own readers.

## Sources
- `core/collectors/usb.cpp`: `UsbCollector`
- `core/collectors/connected.cpp`: `ConnectedCollector`
- `core/collectors/link.h`: how fast a connection can carry data, for every reader that has one
- `core/collectors/link.cpp`: `pcieLinks()`, `sataLinks()`, `usbSpeeds()`, `thunderboltLinks()`, `driveLinks()`
- `core/metrics.def#link`: ids of connection speeds
- `core/metrics.def#usb`: ids of USB
- `core/metrics.def#display`: ids of displays
- `core/metrics.def#board`: ids of the mainboard
- `core/metrics.def#firmware`: ids of the firmware
- `core/metrics.def#device`: ids every kind can have
- `app/qml/ConnectedPage.qml`: the page
- `app/qml/DevicePanel.qml`: the details at the side

## On the page
Topics asked for: `connected`, `bluetooth`, `usb`, `storage`, `network`, `media`, `npu`. No graphs.
The groups and their order are the list `Hardware.connected`. A group without a device is not shown. Compressed memory (`ram`) is
left out.

| Column | What |
|---|---|
| Type | `Hardware.typeName()`: by kind, else by `device.type` |
| Details | the reading named in `detail` of the group, such as `usb.speed`, `display.connector`, `disk.size` |
| Manufacturer | `device.maker` or `disk.maker` |
| Driver | `device.driver` |

Columns at the right are left out when the window is narrow. The details have the groups "Current status", "Configuration" and
"Hardware": they follow the section of each reading, so a new reading appears by itself.

## Call stack
```
Sampler::sample -> UsbCollector::collect()       /sys/bus/usb/devices -> usbType(), mostPower()
Sampler::sample -> ConnectedCollector::collect()
   /sys/class/drm/card0-HDMI-A-1 -> displayName() from the EDID     /sys/bus/pci/devices -> pciName(), appendIdentity()
   /sys/bus/thunderbolt/devices     /sys/class/input     appendPlatform()  /sys/class/dmi/id
page: DeviceListModel for each group -> row -> applicationWindow().inspectDevice(id) -> DevicePanel.show()
      -> DeviceRef, ReadingsFold by section
```

## Readings
| Reading | How |
|---|---|
| `usb.speed`, `usb.version`, `usb.power.most` | `speed` x 1,000,000, `version`, `bMaxPower` ("500 mA": what it may take, not what it takes) |
| `usb.speed.max` | the fastest in `bos_descriptors`, by `usbAbility()`. Not reported for USB 2 devices, and for the slow half of a USB 3 hub |
| `usb.speed.kind`, `usb.speed.max.kind` | `usbName()`: "USB 2.0" for 480 million bits per second |
| `device.maker` | `manufacturer`, `vendor_name`, or DMI |
| `device.driver`, `device.module`, `device.location` | links `driver` and `driver/module`; folder name. By `appendIdentity()`; USB: driver of the first function |
| `device.type` | short code for icon and name. USB: from the classes of its functions, in `usbType()` |
| `display.connector`, `display.mode` | the socket, when the display has a name of its own; first line of `modes` |
| `board.revision`, `firmware.version`, `firmware.date` | `/sys/class/dmi/id`; texts like "To Be Filled By O.E.M." are left out |

## Connection speeds
`link.speed` is the connection as it is set up now, `link.speed.max` the most it can be set to, both in bytes per second, with
the kind of connection in `.kind`. The window writes "PCIe 4.0 x16, 31.5 GB/s". It is the limit of the connection, never the
data moving. `appendLinks()` adds them; readers of graphics, NPU, drives, PCI and Thunderbolt call it.

| Connection | From | How |
|---|---|---|
| PCI Express | `current_link_speed`, `_width`, `max_link_*` | lanes x transfers, less the coding (8/10, 128/130, 242/256). Most: the smaller of the part and the port above it |
| SATA | `ata_link/linkN/sata_spd`, the drive's identify data, `ahci_host_caps` | 6 Gbit/s = 600 MB/s. Most: the smaller of drive and controller |
| USB drive | the USB device above the drive | as `usb.speed` |
| Thunderbolt | `tx_speed` x `tx_lanes` | no most: Linux does not say it |

`link.speed.kind` and `link.speed.max.kind` (Internal, never on a page) hold the words of the kind, such as "PCIe 4.0 ×16"; the window joins them with the number in the row of the table.

## Rules
- Never read the link of a sleeping PCI device: that wakes it.
- A kind with a reader of its own does not belong into `connected.cpp`, or it is listed twice: the NPU is skipped there.
- Input devices on USB, Bluetooth and virtual ones are left out: they have their own entry.

## If something is wrong
| What you see | Look at |
|---|---|
| Wrong icon or type of a USB device | `usbType()`: order hub, bluetooth, camera, audio, drive, printer, mouse, keyboard, phone |
| "USB 1234:5678" | the device has no product name |
| "PCI 1234:5678" | not in `/usr/share/misc/pci.ids`: `backend/base.md` |
| Display named after its socket | no name in the EDID |
| Display missing | `status` of the socket is not "connected" |
| No connection speed | the part sleeps, or has no such files (built-in parts of the chip) |

## Tests
`test_collectors`: `pciExpressSpeeds()`, `driveConnections()`, `usbAbilities()`, `thunderboltSpeeds()`, `whatAUsbDeviceIs()`, `connectedDevices()`; `app_clicks`: `aConnectedDeviceShowsWhatIsKnown()`.


Verified: 8c2abbc51c03
