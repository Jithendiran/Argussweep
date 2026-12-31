# A hardware page: description and frame

## What it does
There is no file for the page of the processor or of the network. `Hardware.qml` describes each page as a list of blocks;
`DevicePage.qml` shows any of them. A new kind of hardware is a new description.

## Sources
- `app/qml/Hardware.qml#rest`: pages, tables of programs, names, icons
- `app/qml/DevicePage.qml`: shows one page of it
- `app/qml/DevicePicker.qml`: the choice between several devices, such as two drives
- `app/qml/Tabs.qml`: the views of a page

What is on each page, reading by reading, is in the files of `hardware/`. The blocks are in `window/blocks.md`.

## Parts of `Hardware.qml`
| Name | Holds |
|---|---|
| `pages` | one entry for each page, in the order of the sidebar |
| `tables` | the table of programs of each part: filter, columns, order. `columns` are the figures of that part and who; `extra` can be added |
| `connected` | the groups of the page "Connected devices" |
| `healthMetrics` | the values of the health card of a drive |
| `kindNames`, `looks` | name, icon and colour by kind or by the code in `device.type` |
| `themeIcons`, `iconName()` | the name of each icon in the desktop's theme |

## A page entry
| Field | Means |
|---|---|
| `title`, `subtitle` | texts at the top |
| `kinds` | kinds of devices the page is about; also decides whether the sidebar shows it |
| `always` | shown on every computer |
| `system` | listed above the hardware |
| `topics` | read as well as the topic with the page's own name |
| `identity` or `state` | the line beside the device's name |
| `noPicker` | no line with the device |
| `blocks`, or `tabs` with blocks each | what is on the page, from top to bottom |

Each block has `type`, the name of its file. `when: page => ...` leaves it out for some devices.

## Call stack
```
Main.open("cpu") -> DevicePage.qml {topic: "cpu"} -> info = Hardware.pages.cpu
  topics: the page's name + info.topics + "processes" when a block needs programs -> Session: window/session.md
  DevicePicker -> DeviceListModel (all of these kinds) and DeviceRef (the chosen one, else "first:KINDS") -> deviceId
  Tabs -> tab -> blocks -> for each: Loader TYPE.qml with def (its entry) and page (this DevicePage)
```
A block asks the page: `page.deviceId`, `page.type`, `page.kind`, `page.read(metric)`, `page.text(source)`.

## Rules
- A description never changes while the app runs, so no page is built again because a value is different.
- No colour in a description: name a tone.
- A block without content sets `shown` to false. It does not set `visible`: the Loader does that.
- Choosing another device closes the details at the side, and the new blocks fade in.
- A device that was unplugged: the page goes back to the first one. None left: "This computer reports no such device".

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| page of hardware | its entry in `pages` | title, kinds, topics, blocks. The sidebar is made from the same entry |
| | `themeIcons`, else a drawing in `app/glyphs/` | its icon |
| | `Tones.topics` in `app/qml/Tones.qml` | its colour |
| table of programs | its entry in `tables`, and a `ProgramsBlock` in the page | filter, columns, order; its place |
| kind of device | its reader | `kind`, and the code in `device.type` |
| | `kindNames`, `looks`, `connected` | its name; icon and colour of the code; its group on "Connected devices" |
| | `docs/API.md` | the kind and the code for other programs |
A page that is not about hardware: `window/frame.md`.

## If something is wrong
| What you see | Look at |
|---|---|
| A block is missing | `when`, `shown`, or an error of its file in the terminal; the file must be in `app/CMakeLists.txt` |
| "This computer reports no such device" | `deviceId` is empty: no device of these `kinds` in `argussweepctl devices TOPIC` |
| The wrong device is shown first | the order of the collector; for networks a connected one goes first |
| A value stays "—" | the reading's topic is not in `topics` |

## Tests
`app_tour`: every page, any QML error is a failure; `app_states`: every tab and device; `app_clicks`: `aDriveSaysMore()`.


Verified: 508e6e4a0b3c
