# Bluetooth: page and readings

## What it does
The page "Bluetooth" shows the computer's radio, its traffic and the paired devices with battery, profile and codec.
Device kinds: `bluetooth-adapter`, `bluetooth` (connected), `bluetooth-paired` (not connected), and `bluetooth-status`, which only
says "no answer yet". BlueZ is asked over the system bus; the bytes come from the kernel.

## Sources
- `service/bluetooth_devices.cpp`: asks BlueZ, adds the traffic
- `service/bluetooth_devices.h`: the class `BluetoothDevices`
- `service/bluez.cpp`: turns BlueZ's objects into devices; no bus in it
- `service/bluez.h`: `BluezObject`, `BluetoothTraffic`
- `core/base/bluetooth.cpp`: `bluetoothCounters()`, bytes through an adapter
- `core/base/bluetooth.h`: its interface
- `core/metrics.def#bluetooth`: the ids
- `app/qml/Hardware.qml#bluetooth`: what is on the page

## On the page
Topic asked for: `bluetooth`. The sidebar has the page only when there is an adapter.

| Shown | Reading |
|---|---|
| Tiles | `bluetooth.power`, `bluetooth.connected` (note `bluetooth.paired`), `bluetooth.send.rate`, `bluetooth.receive.rate` |
| Graph "Adapter traffic" (net-bytes/s) | `bluetooth.receive.rate`, `bluetooth.send.rate`; folds out `bluetooth.receive.total`, `bluetooth.send.total` |
| Table "Paired devices" | type, `bluetooth.state`, `bluetooth.profile`, `bluetooth.codec`, `battery.charge`; a click opens the details |
| Cards | `bluetooth.discoverable`, `bluetooth.pairable`, `bluetooth.version`, `bluetooth.address`, `bluetooth.services` |

## Call stack
```
Sampler::sample -> BluetoothDevices::collect(now)
  every 3 s: connect() -> request()      GetManagedObjects of org.bluez, does not wait, does not start BlueZ
  received() -> readObjects() -> readProperties() -> readValue() -> bluetoothDevices() -> adapter(), knownDevice()
  every time, for each adapter: bluetoothCounters() -> BluetoothTraffic::update() -> CounterRate::update()
```
Until the first answer `collect()` returns the device `bluetooth:status` with the state "waiting": the page shows loading, not
"no Bluetooth". `BluetoothDevices::rest()` forgets everything.

## Readings
| Reading | How |
|---|---|
| `bluetooth.power`, `bluetooth.discoverable`, `bluetooth.pairable` | Adapter1: Powered, Discoverable, Pairable |
| `bluetooth.connected`, `bluetooth.paired` | number of Device1 objects of this adapter that say so |
| `bluetooth.version` | number of the radio, 6 = 4.0 up to 16 = 6.2 |
| `bluetooth.services` | the ids in UUIDs, by the table `kServices` |
| `bluetooth.receive.rate`, `bluetooth.send.rate`, and totals | kernel, ioctl HCIGETDEVINFO; since the radio was switched on; 32-bit counters |
| `bluetooth.state` | Device1 Connected |
| `bluetooth.profile`, `bluetooth.codec` | MediaTransport1: UUID; Codec, and for a maker's codec its first six configuration bytes |
| `battery.charge` | Battery1 Percentage |

## Rules
- Looking must not start BlueZ: the call is sent without auto-start.
- A device's id is a number made from its path. Its address is private and is never sent.
- Devices found nearby but never paired are not shown.

## If something is wrong
| What you see | Look at |
|---|---|
| No page | no answer from BlueZ: `systemctl status bluetooth` |
| Traffic "Not reported" | `bluetoothCounters()`: the socket or the ioctl was refused |
| "Codec of the maker" | the codec is not in `kVendors` |
| A device has the plain Bluetooth icon | its BlueZ icon name is not in `kTypes` |

## Tests
`test_bluetooth`: all; `test_bus`: `everyTopic()`.


Verified: 12817017e1d0
