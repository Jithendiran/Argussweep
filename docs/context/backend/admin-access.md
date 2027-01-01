# Unlock: administrator access from the window and the live view

## What it does
Talks to the root helper: asks for the password, reads protected details, does actions on other users' processes, and locks again.
It also gets the readings that need root but no password (processor power). Once unlocked, it asks for the kinds of the kernel's memory too.

## Sources
- `client/admin_access.cpp`: `AdminAccess`
- `client/admin_access.h`: its class; `AdminAccess::open()` and `AdminAccess::background()`

The other side, and polkit: `backend/helper.md`. The button in the window: `window/frame.md`. The key `U` of the live view:
`live-view.md`.

## Call stack
```
"Unlock" -> AdminAccess::unlock -> helper Unlock -> polkit shows the desktop's own password window (up to 120 s)
   yes        -> prctl(PR_SET_DUMPABLE, 0) -> setUnlocked(true) -> timer until it locks (setting, 3 minutes at first)
   no helper  -> installed() is false -> signal helperMissing -> UnlockHelp.qml
   cancelled  -> nothing is said      other -> signal refused(reason) -> message in the window
while unlocked: Session::refreshProcesses -> AdminAccess::processes -> background(), with reads from RAM only on the page "Memory"
"Lock", or time over -> AdminAccess::lock -> setUnlocked(false) -> takePermissionBack() at polkit
   -> Session clears the helper's processes from memory
```

| Kind of question | Function | Password window |
|---|---|---|
| a click: details, list, action | `AdminAccess::call()` | may appear |
| repeated: `AdminAccess::processes()` | `AdminAccess::background()` | never; when the permission has run out, it locks |
| `AdminAccess::hardware()` | `AdminAccess::open()` | never needed |
| `AdminAccess::kernelMemory()` | `AdminAccess::background()` | never; asked only while unlocked |

## Rules
- The window talks to the helper itself, not through the service. Otherwise each program of the user could use the permission.
- polkit gives the permission to one process: this window, or this `argussweepctl`. Another program that asks gets its own question.
- After unlocking, other programs of the user can no longer read this window's memory (`PR_SET_DUMPABLE`), also after locking.
- "Lock" really gives the permission back (`takePermissionBack()`). Hiding the values would not be enough.
- An answer from before the last lock is dropped (`m_generation`).

## If something is wrong
| What you see | Look at |
|---|---|
| "One step before the first unlock" | the package is not installed: a build folder has no helper |
| No password window appears | no polkit agent runs in the session, or the helper cannot start: `journalctl -u argussweep-helper` |
| It locks by itself too early | the setting "Lock automatically after"; or polkit forgot: `AdminAccess::background()` got "needs administrator" |
| Unlocking changes the page's layout | it must not: `AccessBar.qml` keeps the place of the longer text |

## Tests
`test_bus`: `administrator()`, `withoutHelper()`. By hand with a real password: `tests/unlock-vm.sh`. `app_states` in all four
answers: `ADMIN=allow`, `deny`, `cancel`, `missing`.


Verified: 97f5e2fbd167
