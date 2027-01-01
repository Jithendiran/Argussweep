# The window: pages, sidebar, details at the side, lock

## What it does
One window with the list of pages, one page at a time, and the details of one thing beside it. It also holds the two questions that
are asked before something is lost, the popup "About", and the button that unlocks protected details.

## Sources
- `app/qml/Main.qml`: the window; opens pages, details and "About"; the two questions
- `app/qml/AppDialog.qml`: the frame of every popup: width, and room around text and buttons
- `app/qml/Sidebar.qml`: the list of pages
- `app/qml/Page.qml`: the frame of every page: banner, title, lock button, content
- `app/qml/AccessBar.qml`: "Unlock", "Lock" and the time that is left
- `app/qml/LockButton.qml`: the small lock in the place of a protected value
- `app/qml/StatusBanner.qml`: "The monitor service does not answer"
- `app/qml/UnlockHelp.qml`: what to do when the helper is not installed
- `app/qml/InspectorFrame.qml`: frame of the details: title and "Close"
- `app/qml/InspectorScroll.qml`: their content, scrolling

## Call stack
```
click in the sidebar, a tile, a link -> Main.open(name, options)
   a name of Hardware.pages -> DevicePage.qml with its topic      other names -> OverviewPage.qml, ProcessesPage.qml ...
   "usb" -> "connected"     unknown -> "overview"     the open page -> only the options are set
   "about" -> AboutDialog, a popup over the page that stays
Main.inspectProcess / inspectDevice / inspectService / inspectDrive -> inspector.show(kind, subject) -> KINDPanel.qml, its show()
page.topics and "is the window seen" -> two Bindings -> Session: window/session.md
"Force quit" -> forceQuit.ask() -> yes -> ProcessActions::run          stop, restart -> serviceQuestion.ask() -> ServiceActions::run
```
`options` are properties of the page: `open("cpu", {tab: 1})`, `open("processes", {search: "name"})`.

## Sizes
| Property of Main.qml | Means |
|---|---|
| `wide` | the sidebar is always there; else a button opens it as a drawer |
| `roomForBoth` | details beside the page; else in its place |

A page entry is shown when `always` is set, the page is open, or one of its `kinds` is in `Session.kinds`. That the sidebar is
folded to icons, and that "Hardware" is folded, is saved in the settings.

## Rules
- Only one page exists. Closing it frees everything on it.
- A page fades in once it has something to show, at the latest after 1.5 seconds (`Page.qml`).
- Choosing another device on a page closes the details: they belong to the one before (`DevicePage.qml`).
- Every popup is an `AppDialog`.
- In a window too low for Kirigami's slide-in a popup appears without it: Qt would report a binding loop (`AppDialog.qml`).
- In a narrow window the lock button shows its icon only, and a long title takes a second line.
- A page that does not scroll as a whole (apps, services) has a `leastHeight`: in a lower window it scrolls too, so that its
  list keeps some rows.
- The question before a service is stopped names it as the list does, without ".service".
- Closing the details sets `inspector.kind` to ""; nothing is read for them any more.
- The same panel stays for the next process, so that folded groups and the scroll position stay.
- Ending without saving and stopping a service are always asked first, here and nowhere else.
- Messages about actions are notifications of the desktop: `window/menus-messages-search.md`. Only the reason why unlocking failed
  is shown in the window.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| page that is not about hardware | `otherPages` in `app/qml/Main.qml` | its name and its file |
| | an `Entry` in `app/qml/Sidebar.qml` | its place in the sidebar |
| | its own file, listed in `app/CMakeLists.txt` | its `topics` and its content |
| kind of details at the side | a function such as `inspectDevice()` in `app/qml/Main.qml` | opens them |
| | a file such as `app/qml/DevicePanel.qml` | their content, with `show()` |
| popup | an `AppDialog`, and `dialogOpen` in `app/qml/Main.qml` | its content; that typing belongs to it and not to the page |

## If something is wrong
| What you see | Look at |
|---|---|
| A page opens as "Overview" | its name is not in `Hardware.pages` or `otherPages` |
| A page is not in the sidebar | `window/session.md`, "which parts exist" |
| Details stay empty | the panel's `show()`; the id of the subject |
| The page moves while the lock counts down | `AccessBar.qml` keeps the place of the longest text (`widest`) |
| Unlock does nothing | `backend/admin-access.md` |

## Tests
`app_clicks`: `theSidebarLeadsEverywhere()`, `theOverviewLeadsToTheDetails()`, `theAppStartsOnEveryPage()`,
`aNarrowWindowKeepsEveryTool()`; `app_states` opens every dialog and menu.


Verified: cc4a23dd6ba0
