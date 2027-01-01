# app: the window (models in C++)
Rules for the whole repository: /AGENTS.md. Read it first.
Session, models, settings, menus: `docs/context/window/`. Processes: `docs/context/processes/`.
## How it works
`Session` is the one object all pages share. A page names its topics; `Session` asks the source for them, puts the
helper's readings beside the service's, and emits `devicesChanged` or `processesChanged`. The models then compare the
new values with the rows they show and report only what is different, so a view never makes a row anew.
`Session` reads the hardware as long as the app runs, so no graph has a hole; the lists of the open page only while the
window can be seen. The kinds of devices found decide which pages are offered. Replies that belong to an earlier page or unlock are dropped.
Unlock is for processes of others, those of one's own that Linux protects, and the kinds of kernel memory,
and must not move what is on the page. Locking clears them from memory.
Settings are kept with KConfig in `argussweeprc`; a second copy (`ARGUSSWEEP_INSTANCE`) has a file of its own.
## Files
- `main.cpp`: start: refuses root, makes the source, the session and the window
- `about.h`: name, version, licence, author and contact address
- `session`: what all pages share: topics, state, devices, processes
- `settings`: the user's choices, saved at once
- `device_models`: devices, readings, one device, one reading: the same four models for every kind of hardware
- `process_model`: processes: filter, search, groups, order, sums
- `process_inspector`: details and lists of the chosen process
- `process_actions`: quit, pause and the rest, first as the user, then through the helper
- `service_model`: services: filter, order, counts
- `service_actions`: start, stop, restart, continue, through systemd
- `history`: the last minutes of every number, for the graphs; never saved
- `list_sync.h`: changes a list with the fewest signals; base of all list models
- `formatter.h`: numbers as text for QML
- `app_names`: icons of apps; their names and groups come from `client/app_group`
- `notifier`: messages as notifications of the desktop
- `desktop_menu`: menus in windows of their own, as the desktop draws them
- `text_menu`: such a menu for every text field
- `type_to_search`: typing anywhere goes to the search field
- `offline.h`: pages cannot reach the internet
- `glyphs.cpp`: adds our drawings to the desktop's icon loader
- `glyphs.h`: its interface
- `glyphs/`: our drawings, 24 x 24, used where the icon theme has none
- `qml/`: pages and their pieces, see its own notes
## Do not
- Do not reset a model: change it through `SyncedListModel::sync`.
- Do not let two properties share a NOTIFY signal when a binding on one writes to the other: that is a loop.
## Done when
`test_models` passes (Qt's model tester checks every change), and the app tour, `clicks` and `steady` too.
## Traps
- `KSycoca` finds no menu entry in a test unless `XDG_CONFIG_DIRS` has `menus/applications.menu` before the first question.
- The bundled icons need the `ColorScheme-Text` style of the others, or they are dark on dark.
Verified: 7440b3258554
