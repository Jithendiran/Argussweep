# service: argussweepd, runs as the user
Rules for the whole repository: /AGENTS.md. Read it first.
In detail: `docs/context/backend/monitor-service.md`; its readers in `docs/context/hardware/` and `docs/context/window/services.md`.
## How it works
Answers on the session bus. Clients subscribe to topics with an interval; only those are read, on one thread, as often
as the fastest client wants. `Sampled` only signals; clients fetch. When the last client leaves the bus, it ends.
What other daemons know (systemd, BlueZ, UDisks2, PipeWire) is asked for without waiting: a collector returns the last
answer and sends the next question. Until the first answer there is a status reading that says "waiting".
## Files
- `main.cpp`: start; refuses to run as root
- `monitor_service`: the D-Bus methods, and the timer
- `subscriptions`: who wants what how often
- `systemd_units`: services
- `media_streams`: cameras, sound devices and who uses them, from PipeWire; opened without its real-time module (memory leak)
- `bluetooth_devices`: asks BlueZ
- `bluez`: turns its answer into devices
- `drive_health`: asks UDisks2 for the drives' own values
## Do not
- Do not add threads, and do not push data to clients.
- Do not call the root helper from here: every program of the user would get the app's permission.
## Done when
`scripts/test.sh` passes, `test_subscriptions`, `test_bluetooth` and `test_bus` included.
## Traps
- `subscriptions` and `bluez` have no D-Bus in them on purpose, so that they can be tested alone.
- A sample right after another gives wrong speeds: `subscriptionsChanged` keeps a distance.
Verified: afa5c49d4e7b
