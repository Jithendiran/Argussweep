# Network: page and readings

## What it does
The page "Network" shows the traffic of one adapter, its settings, and which apps use it. Device kinds: `net` (a real adapter) and
`net-virtual` (VPN, bridge, container), id `net:NAME`. The loopback `lo` is left out.

## Sources
- `core/collectors/network.cpp`: `NetworkCollector`
- `core/base/wifi.cpp`: speeds of Wi-Fi, of the connection and the most the adapter can, asked over nl80211
- `core/base/ethernet.cpp`: the fastest speed of a cable port, asked over ethtool
- `core/base/ethernet.h`: its interface
- `core/base/wifi.h`: its interface
- `core/metrics.def#net`: the ids
- `app/qml/Hardware.qml#network`: what is on the page
- `app/qml/Hardware.qml#net`: table "Apps using this adapter"
- `app/qml/UnlinkedBlock.qml`: card "Not linked to an app"

## On the page
Topics asked for: `network` and `processes`. The adapter shown first is a connected one (`first:` in `DeviceRef`).

| Shown | Reading | Remarks |
|---|---|---|
| Graph "Adapter traffic" (net-bytes/s) | `net.receive.rate`, `net.send.rate` | with big numbers, "of up to" `net.link_speed.receive` and `net.link_speed`: the connection now. Everything through the adapter: TCP, UDP, headers. Folds out: `net.receive.total`, `net.send.total`, `net.errors`, `net.dropped` |
| "Not linked to an app" | adapter - sum of all programs | never below 0 |
| Card "Connection configuration" | `net.state`, `net.link_speed`, `net.address`, `net.address6`, `net.mtu` | |
| Card "Adapter hardware" | driver, module, `net.hardware_address`, `net.temperature`, `net.link_speed.max` | |
| Table "Apps using this adapter" | per program: receive, send, connections | TCP only: `processes/network-use.md`. Table and "Not linked to an app" below it add up to the adapter |

## Call stack
```
Sampler::sample -> NetworkCollector::collect(now)
  readAddresses()                getifaddrs
  readAdapter() for each /sys/class/net/NAME
     statistics/rx_bytes, tx_bytes -> CounterRate::update()
     operstate, speed;  Wi-Fi and up: wifiBitRates() -> stationBitRate()
     topRate(): once per adapter: ethernetTopRate() or wifiTopRate(); rest() forgets it
     hwmonTemperature(), appendIdentity()
"Not linked": UnlinkedBlock.rest() = reading of the adapter - ProcessModel.totals
```

## Readings
| Reading | From | How |
|---|---|---|
| `net.receive.rate`, `net.send.rate` | `statistics/rx_bytes`, `tx_bytes` | per second; the unit (bits or bytes) is a setting |
| `net.receive.total`, `net.send.total` | the same | since the start |
| `net.errors`, `net.dropped` | rx + tx of `errors`, `dropped` | |
| `net.state` | `operstate` | up = "Connected", down = "Not connected", else "Unknown" |
| `net.link_speed`, `net.link_speed.receive` | `speed` in Mbit/s; Wi-Fi: the rates of sending and receiving | below 1 = not known |
| `net.link_speed.max` | ethtool link modes; Wi-Fi: HT, VHT and HE abilities | not reported for Wi-Fi 7 |
| `net.address`, `net.address6` | getifaddrs | several joined by ", "; "None" when there is none |
| `net.hardware_address`, `net.mtu`, `net.temperature` | `address`, `mtu`, hwmon | |

An adapter is Wi-Fi when it has a folder `wireless` or `phy80211`, and virtual when it has no `device`.

## Rules
- Rates of programs and of the adapter are measured a few milliseconds apart: sums agree within about 1 % while only TCP runs.
- A question to the Wi-Fi driver waits at most 0.2 seconds.

## If something is wrong
| What you see | Look at |
|---|---|
| "Unknown" for a VPN | normal: such adapters have no carrier |
| Browser shows little traffic | much of the web is QUIC (UDP); it is in "Not linked to an app" |
| Link speed says "Not connected" | made by `ReadingListModel` from `net.state`, when there is no speed |
| Wi-Fi speed missing | `wifiBitRates()`: not connected, or the driver gives no `NL80211_STA_INFO_TX_BITRATE` |
| Traffic counted twice | once on the VPN, once on the adapter below it: both are right |

## Tests
`test_collectors`: `network()`; `test_base`: `wifiRate()`, `wifiTopSpeed()`, `ethernetTopSpeed()`; `test_processes`: `networkUse()`.


Verified: 01648465b3e8
