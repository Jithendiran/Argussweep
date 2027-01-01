# Overview: the start page

## What it does
The state of the whole computer on one page: up to four tiles with small graphs, two lines for the drive and the load, and the apps
that use the most. Every part leads to its own page.

## Sources
- `app/qml/OverviewPage.qml`: the page

Tiles are `Tile.qml` (`window/blocks.md`), the lists of apps `TopApps.qml` (`processes/table-on-a-page.md`).

## On the page
Topics asked for: `cpu`, `memory`, `gpu`, `network`, `storage`, `processes`.

| Shown | Device | Readings | Click |
|---|---|---|---|
| Tile "Processor" with graph | `cpu` | `cpu.usage`; below: `cpu.temperature`, `cpu.frequency`, `cpu.power` | page cpu |
| Tile "Memory" with graph | `memory` | `memory.used`, "of" `memory.total`; the graph shows `memory.usage` in percent | page memory |
| Tile "Graphics" with graph | `first:gpu`; no card, no tile | `gpu.usage`; below: `gpu.temperature`; then "Reserved" `gpu.vram.used`, "Shared" `gpu.shared.used` | page gpu |
| Tile "Network" with graph | `first:net,net-virtual`: a connected adapter first | `net.receive.rate` and `net.send.rate`: two lines | page network |
| "System drive" | `named:volume:/` | `volume.usage`, `volume.free` | page storage |
| "System load" | `cpu` | `system.load`: the averages of 1, 5 and 15 minutes | page cpu |
| Top applications | processes | five apps each by processor, memory, graphics, network download | processes, searched for the app |

## Call stack
```
DeviceRef finds the device -> ReadingRef for the large number -> Tile.qml -> BigValue.qml
facts(device, metrics) -> Session.text() for the small line; values that are not known are left out
Tile.lines -> Graph.qml -> window/graphs.md
TopApps.qml -> ProcessModel with limit 5, order held while the pointer is on it
```

## Rules
- The lists of apps are always five rows high, and amounts have a place for the longest text. Nothing below moves.
- The network tile changes to two lines by the longest text there can be ("888.8 Mbit/s"), not by the value of now: otherwise it
  would jump.
- "Processor" power is there only on pages with the topic `cpu` and with the helper installed.

## If something is wrong
| What you see | Look at |
|---|---|
| Wrong network adapter | `DeviceRef::find()`: the first one whose `net.state` is "Connected" |
| No tile for graphics | no device of the kind `gpu`: `hardware/graphics.md` |
| No system drive | no volume with the name "/": `hardware/storage.md` |
| Values wrap over two lines | `rates.narrow` in the page, `widest` in `TopApps.qml` |

## Tests
`app_clicks`: `theOverviewLeadsToTheDetails()`; `app_steady`; pictures of `app_tour`.


Verified: 5a4fe34580b7
