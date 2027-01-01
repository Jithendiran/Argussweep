# process: everything about processes
Rules for the whole repository: /AGENTS.md. Read it first.
In detail: `docs/context/processes/`.
## How it works
A process is its ID plus its start time, because Linux uses IDs again. `ProcessHandle` opens `/proc/ID` once, compares
the start, and reads only through that open folder. The table keeps the counters of the last scan to work out speeds;
costly things (open files, sockets) are looked through every few scans.
## Files
- `handle`: names and opens one process
- `table`: all processes with their use of every part
- `details`: single readings of one process
- `lists`: threads, open files, connections, variables, limits
- `control`: the six actions; signals go through a pidfd
- `sockets`: connections and their TCP counters, from the kernel's list
- `memory_reads`: what a process fetches from RAM, from the counters of the processor
- `app_id`: which app a process belongs to, from its control group
## Do not
- Do not act on a bare ID, and do not add an action that takes a path or a command.
- Do not touch a file on a network drive: `statx` with `AT_STATX_DONT_SYNC` only.
## Done when
`test_processes` passes; it uses real child processes. `accuracy.sh` compares with `ps` and `ss`.
## Traps
- The program chooses its name, brackets included: /proc/ID/stat is read from the last bracket.
- Priority and processor threads have no pidfd call: the start time is compared right before, a tiny gap stays.
Verified: beea514e2798
