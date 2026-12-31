# Camera and sound: page and readings

## What it does
Shows sound outputs, microphones and cameras, and which program is using them right now. All of it comes from PipeWire.
Device kinds: `audio-output`, `audio-input`, `camera`, and for the users `audio-playing`, `audio-recording`, `camera-user`.

## Sources
- `service/media_streams.cpp`: the connection to PipeWire
- `service/media_streams.h`: the class `MediaStreams`
- `core/metrics.def#media`: the ids
- `app/qml/Hardware.qml#media`: page and table "Programs using sound or cameras"

## On the page
Topics asked for: `media` and `processes`.

| Shown | Reading |
|---|---|
| Table "Outputs, microphones and cameras" | kind, `media.state` |
| Table "Active streams" | app, what it does, `media.device`, `media.state` |
| Table "Programs using sound or cameras" | processes whose number is a `media.pid`, or with an open `/dev/video*` (`kFlagUsesCamera`) |

## Call stack
```
Sampler::sample -> MediaStreams::collect()
  not connected: Connection::open() -> settle()        waits at most 50 ms, for the first answers
  Connection::update()  -> iterate(0) until nothing is left
     PipeWire calls back, inside this call only:
     onGlobal()  new node (classOf() decides), link or client     onNodeInfo()  state, process, name
     onGlobalRemoved()                                   onError()     connection lost: opened again next time
  Connection::devices()  -> nodes, each with the device it is linked to
table: ProcessModel::onDevice() / matches() with the filter UsesMedia
```
`MediaStreams::rest()` closes the connection. There is no thread: nothing of PipeWire runs outside `collect()`.

The connection is made without PipeWire's real-time module (`module.rt=false` in `MediaStreams::Connection::open()`). With the module,
memory was kept at each reconnect, about 4 KB. `test_media` checks it with the memory checker.

## Readings
| Reading | How |
|---|---|
| `media.state` | node state: running "In use", idle "Ready", suspended "Not in use", creating "Starting" |
| `media.pid` | `application.process.id` of the stream, which PulseAudio programs set; else the process of its PipeWire client (`pipewire.sec.pid`). Not shown, joins stream and process |
| `media.device` | name of the device at the other end of a link; a program there is never taken for one |

The name is the app's own (`application.name`), else the node's description.

## Rules
- A `Node` must not move in memory: PipeWire keeps its address. Keep it behind a `unique_ptr`.
- Names come from the programs themselves: always through `cleanText()`.

## If something is wrong
| What you see | Look at |
|---|---|
| No page | PipeWire is not running for this user, or has no device |
| A browser but no website | PipeWire does not know more |
| Camera in use, no stream | the program opened `/dev/video0` directly: it is in the table of programs only |
| A device is missing | its media class is not in `kClasses` |

## Tests
`test_bus`: `everyTopic()`; `test_models`: `onlyTheUsersOfOnePart()`; `test_media`: memory at reconnecting. The connection has no
test with sample data: by hand `tests/accuracy.sh` plays silence with `pw-play` and `paplay` and compares with `pw-dump`.


Verified: 6ebdb735bea2
