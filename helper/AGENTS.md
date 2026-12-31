# helper: argussweep-helper, the only part that runs as root
Rules for the whole repository: /AGENTS.md. Read it first.
In detail: `docs/context/backend/helper.md`.
## How it works
Started on the system bus when asked. It has eight calls, asks polkit for each, writes no file, has no network, and
its service file keeps only five root rights (`data/helper.service.in`). It ends when unused. `GetHardware` needs no password (action `.hardware`); `GetKernelMemory` needs the password (action `.read`). It limits how
often each reads anew.
## Files
- `main.cpp`: start
- `helper_service`: the eight calls
- `authorizer.h`: the interface "may this caller do this?"
- `polkit_authorizer`: the real one
## Do not
- Do not add a call that takes a path or a command, writes a file or starts a program.
- Do not test as root on a computer that is used; use `tests/unlock-vm.sh`.
## Done when
`scripts/test.sh` passes (a stand-in answers instead of polkit), and after a change to permissions `unlock-vm.sh`.
## Traps
- `read` never includes `control`: looking must not allow ending a process.
- Every program of the logged-in user gets what `.hardware` allows: put nothing of a user's programs behind it, and nothing of
  the kernel's memory: that list is behind the password too.
Verified: 5b0200a52245
