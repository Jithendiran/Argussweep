# core: reads Linux
Rules for the whole repository: /AGENTS.md. Read it first.
In detail: `docs/context/value-path.md`, and in `docs/context/backend/` `readings-and-topics.md` and `base.md`.
## How it works
Plain C++. `sampler` runs the collectors of the wanted topics and keeps the last result. A collector returns devices,
each with readings; a reading is an id from `metrics.def`, a status and a value in base units.
Three tables are written once and everything else is made from them: `metrics.def`, `topics.def` and
`collectors/hardware.def`. The enums, public names, the answer to `Describe` and the list of collectors follow.
## Files
- `base/`: files, numbers, rates, and what Linux tells only through sockets
- `collectors/`: one file for each kind of hardware
- `process/`: processes: table, details, lists, actions
- `metrics.def`: every reading: id, label, unit, access, section, source, explanation
- `metrics`: the types of a reading, and the catalogue made from the table
- `topics.def`: every topic a client can ask for
- `topics`: a set of topics
- `collector.h`: the interface of a hardware reader, and the paths tests replace
- `sampler`: reads what is wanted, puts the rest to sleep, measures the time
- `constants.h`: limits and times that several files share
## Do not
- No Qt, no D-Bus, no threads, no global state here: other programs can use this library alone.
- Do not return 0 for a value that could not be read; give the reading its status.
## Done when
`scripts/test.sh` passes, with sample files for every new kernel file.
## Traps
- An id in one of the tables is public: never rename or reuse it.
- This folder is compiled with `-Wconversion -Wsign-conversion`.
Verified: e39d967c1431
