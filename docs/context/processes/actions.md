# Actions on a process: quit, pause and the rest

## What it does
Six things can be done to a process: quit, force-quit, pause, resume, set-priority, set-threads. Nothing else is possible through
the service or the helper. An app stands for all its processes.

## Sources
- `core/process/control.cpp`: does the action
- `core/process/control.h`: `ProcessAction`, `controlProcess()`
- `app/process_actions.cpp`: tries as the user, then through the helper; says how it went
- `app/process_actions.h`: the class `ProcessActions`
- `app/qml/ProcessMenu.qml`: the menu, and the dialog for processor threads

## Call stack
```
ProcessMenu.openFor(row) takes the keys at this moment -> an entry -> ProcessActions::run(name, keys, action, argument)
  force-quit goes through the question in Main.qml first (forceQuit.ask)
  quit: ProcessActions::mainProcesses keeps only the processes whose parent is not of the same app
  for each key: ProcessActions::runOne as the user -> DBusSource::control -> MonitorService::control -> controlProcess()
     refused by Linux -> remembered; afterwards one by one through AdminAccess::control -> HelperService::control (password)
  ProcessActions::finished -> signal message -> Notifier::show (one message for all)
  quit: after 5 seconds ProcessActions::checkGone -> stillRunning -> Notifier::offerForceQuit -> click -> question in Main.qml
```

## What each action does
| Action | System call | Remarks |
|---|---|---|
| quit | SIGTERM | the program may save and ask |
| force-quit | SIGKILL | always asked first: unsaved work is lost |
| pause, resume | SIGSTOP, SIGCONT | |
| set-priority | setpriority for each thread | -20 to 19; the menu has -5, 0, 10, 19. Below 0 needs the administrator |
| set-threads | sched_setaffinity for each thread | a list such as "0-3,6", read by `parseCpuList()` |

## Rules
- Signals go through a pidfd that is opened first; then `ProcessHandle::open()` compares the start time. An action can never hit a
  new process with an old number.
- Priority and threads have no pidfd call: `forEveryThread()` checks the identity right before each call. A tiny gap stays.
- PID 0 and 1 and kernel threads are always refused.
- No action takes a path or a command. Do not add one.
- Collections ("Background services", "Other processes", the kernel) have no actions: `ProcessModel::keysOf()` is empty for them.
  Ending them all would end the desktop session.
- The helper writes who did what to its journal.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| action | `ProcessAction` in `core/process/control.h`, `kActionNames` in `core/process/control.cpp` | the action and its name on D-Bus |
| | `controlProcess()` in `core/process/control.cpp` | the system call |
| | `app/qml/ProcessMenu.qml` | its entry in the menu |
| | `doneText()` in `app/process_actions.cpp` | the message when it worked |
| | `docs/API.md` | its name for other programs |
| time until "is still running" | `kTimeToQuit` in `app/process_actions.cpp` | 5 seconds |
Service, helper and client hand the name on. They know no single action.

## If something is wrong
| What you see | Look at |
|---|---|
| The entries are grey | a collection or the kernel, see above |
| A password window for a process of your own | Linux refused the first try, usual for a priority below 0 |
| "is still running" after "Quit" | the program ignored SIGTERM or shows a question: `checkGone()` after `kTimeToQuit` |
| No message at all | notifications are switched off in the desktop, or `window/menus-messages-search.md` |
| Who ended a process as administrator | `journalctl -u argussweep-helper` |

## Tests
`test_processes`: `control()`, `protectedProcesses()`; `test_base`: `cpuLists()`; `test_models`:
`actionsAskTheAdministratorOnlyWhenNeeded()`, `quitAsksOnlyTheMainProcess()`; `app_clicks`: `pauseContinueForceQuit()`,
`forceQuitFromTheNotification()`, `priorityThreadsAndQuit()`, `collectionsHaveNoActions()`.


Verified: fa573f55ce45
