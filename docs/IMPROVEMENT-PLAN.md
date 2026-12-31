# Argussweep improvement plan

## Reliability

1. Run the GUI and collectors for an hour at 500 ms with five minutes of graph history. Switch pages, themes and menus while a test workload starts and exits processes. Record proportional memory, open file descriptors and outstanding D-Bus calls after warmup. This distinguishes a growing leak from allocations that stay resident in Qt's caches.
2. Exercise the D-Bus owner changing, slow replies, and repeated Lock and Unlock in integration tests. Run the race checks with instrumented dependencies where possible. Keep the known PID reuse window for priority and affinity changes on the checklist when evaluating kernel support.
3. Profile the KDE shutdown allocations with library debug symbols. The existing GUI test and the revised one both report 54,058 bytes in 497 allocations at exit. Track this separately from memory growth while the app runs.

## UI

1. Offer column presets on the Processes page: processor and memory, graphics, storage, and network.
2. Show where each unavailable metric comes from. In particular, distinguish reserved graphics memory, GPU use of system RAM, and the overall system RAM total. Explain unlock, sleeping hardware and unsupported driver readings in place.
3. Repeat the picture tour with a light and a dark colour scheme, large fonts and a custom Plasma theme beside Breeze.

## Performance

1. Measure a quiet desktop and one with thousands of processes using the same refresh interval, pages and viewport. Track median and peak CPU, proportional memory and longest collection time per topic. Include a minimized window.
2. Start with the process collector. Profile `/proc` enumeration, file descriptor scans, socket accounting and D-Bus serialization separately. Consider collecting drive, network and graphics detail that no graph shows only when the active view needs it. Check per-device process lists before changing subscription behavior.
3. Profile the Qt window before replacing the graph renderer. With longer timelines or many CPU threads, draw to screen resolution and preserve per-pixel minimum and maximum values so short peaks stay visible. Reuse chart histories and reduce process row formatting only where profiling shows time spent there.

## Glitches to fix

1. Overview, card "Network · Wi-Fi": the line graph ran past the card's edge. Every graph is now clipped to its area, but
   the tests never showed the fault, so look for it on a real screen.

## Left out of the design for now

The mock-up shows a few values Linux or the drivers do not give to a program of the user. They are not in the app, because a
made-up value is worse than none: the bandwidth of graphics, which kind of core a thread runs on, and which program uses Bluetooth.
