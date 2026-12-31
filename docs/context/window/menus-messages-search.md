# Menus, messages, and typing to search

## What it does
Three small services of the window: menus drawn by the desktop, messages as notifications of the desktop, and the search field that
takes what is typed anywhere on a page.

## Sources
- `app/desktop_menu.cpp`: `DesktopMenu`, `MenuEntry`: a real `QMenu` described in QML
- `app/desktop_menu.h`: their classes; `showMenu()`
- `app/text_menu.cpp`: the menu of text fields: undo, cut, copy, paste
- `app/text_menu.h`: `TextMenu`
- `app/notifier.cpp`: messages as notifications
- `app/notifier.h`: `Notifier`
- `app/type_to_search.cpp`: moves the focus to the search field
- `app/type_to_search.h`: `TypeToSearch`

## Call stack
```
menu:     DesktopMenu { MenuEntry {...} } -> open(below) -> DesktopMenu::fill -> showMenu -> QMenu -> click -> MenuEntry.triggered
text:     right click or menu key -> TextMenu::eventFilter -> textAt -> TextMenu::open -> showMenu
message:  ProcessActions::message, ServiceActions::message -> Notifier::show -> notification "result"
          ProcessActions::stillRunning -> Notifier::offerForceQuit -> notification "notClosed" -> click -> forceQuitWanted -> Main.qml
search:   key press -> TypeToSearch::eventFilter -> focus to the field -> the window gives it the key -> PageSearch.edited
```

## Rules
- No menu of Qt Quick: it is painted inside the window, where the desktop cannot blur what is behind it. The menus of
  `Qt.labs.platform` crash when entries change.
- `showMenu()` ties the menu to the window: Wayland places it only then.
- An entry that cannot be used now is left out (`visible`): a greyed one looks like the others.
- An entry is the receiver of its own click: when the page is gone, a late click does nothing.
- The kinds of notifications are named in `data/app.notifyrc.in`; the names must be the same in `notifier.cpp`. The user can silence
  each in System Settings.
- `TypeToSearch` types nothing itself, and does nothing while a text field has the focus, a menu or dialog is open (`busy`), or for
  a space, which presses the focused button, and shortcuts.

## If something is wrong
| What you see | Look at |
|---|---|
| Menu appears in the wrong place | `showMenu()`: no transient parent |
| No messages | the notifyrc file is not installed: `backend/installation.md`; or silenced by the user |
| Typing does nothing | `PageSearch.qml` `busy`; the field is not visible |
| Typing goes to the table during a dialog | `Main.dialogOpen` does not know the dialog |

## Tests
`app_clicks`: `textFieldsHaveTheDesktopsMenu()`, `typingIsForTheDialog()`, `forceQuitFromTheNotification()`, `searchAndOpenAProcess()`.


Verified: 1c0bf50b5e87
