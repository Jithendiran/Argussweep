# Network use of each process

## What it does
Lists the connections of the computer with their byte counters, and gives each connection to the process that owns it. The columns
"Download", "Upload" and "Connections" and the page "Network" come from here.

## Sources
- `core/process/sockets.cpp`: asks Linux for the socket list (the source of `ss`)
- `core/process/sockets.h`: `SocketSample`, `readSockets()`, `bytesOnAdapter()`

## Call stack
```
ProcessTable::scan -> ProcessTable::refreshSockets(now)
  readSockets()  netlink SOCK_DIAG, four questions: TCP and UDP, each for IPv4 and IPv6
     readOwnAddresses()  which address belongs to which adapter
     isLoopback()        connections inside this computer are left out
     adapterOf()         the adapter it is bound to, else the one that has its own address
     readCounters()      tcpi_bytes_received, tcpi_bytes_sent, tcpi_segs_in, tcpi_segs_out
       bytesOnAdapter()  adds the headers of every packet
  CounterRate for each socket -> bytes per second
ProcessTable::refreshDevices  /proc/PID/fd: "socket:[N]" -> the numbers of its connections
ProcessTable::addTraffic      adds them up: total, and for each adapter in ProcessSample::uses
```

## Rules
- Bytes are those the adapter carries: content, headers of every packet (Ethernet 14, IPv4 20 or IPv6 40, TCP 20, time stamps 12),
  answers without data, and what was sent twice. Only so do the programs add up to the adapter.
- Linux counts bytes for TCP only. UDP connections (many video calls, HTTP/3) are counted as connections, but have no speed.
- Two processes that share a connection: it counts for the first one only, or the sum would be too high.
- A connection that is new since the last scan starts at 0 at the time of that scan, so its first bytes are not lost.
- Waiting for one answer of Linux ends after 0.2 seconds. The list is then what has arrived.

## If something is wrong
| What you see | Look at |
|---|---|
| Sum of all programs is lower than the adapter's speed | normal: UDP, other users' programs, connections that ended between two scans. The card "Not linked to an app" shows it |
| A program uses the network but is not listed | another user's process (`/proc/PID/fd` is closed to you): unlock |
| Everything is empty | netlink was refused: `RestrictAddressFamilies` in `data/monitor.service.in` must have AF_NETLINK |
| Counted in the total, but under no adapter | a socket that listens on every adapter has no address of its own: `adapterOf()` gives nothing |

## Tests
`test_processes`: `networkUse()`, `packetsHaveHeaders()`, `connectionsInsideThisComputerAreLeftOut()`. By hand: `tests/accuracy.sh` compares with `ss`.


Verified: a14e4241e84f
