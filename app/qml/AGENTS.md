# qml: pages and their pieces
Rules for the whole repository: /AGENTS.md. Read it first.
What each page shows, reading by reading: `docs/context/hardware/`. Frame, blocks, graphs, look: `docs/context/window/`.
## How it works
`Main.qml` holds the sidebar, one page at a time, and the details of one thing at the side. The page of a part of the
computer is not a file but a description in `Hardware.qml`: a title and a list of blocks. `DevicePage.qml` shows any of
them, and a block is one file that takes `def` (its entry) and `page`. Several kinds of hardware so share each block.
Descriptions never change while the app runs. Values reach the screen through `ReadingRef` or a model, one by one.
## Files
Window
- `Main.qml`, `Sidebar.qml`, `Page.qml`: window, list of pages, frame of every page
- `AccessBar.qml`, `StatusBanner.qml`, `UnlockHelp.qml`, `LockButton.qml`: unlocking, and why nothing moves
Pages
- `OverviewPage.qml`, `TopApps.qml`: start page
- `ProcessesPage.qml`, `ServicesPage.qml`, `ConnectedPage.qml`, `SettingsPage.qml`: one page each
- `AppDialog.qml`, `AboutDialog.qml`: the frame of every popup, and "About"
- `Hardware.qml`: all hardware pages as descriptions, tables of programs, names and icons
- `DevicePage.qml`, `DevicePicker.qml`, `Tabs.qml`: shows such a description
Blocks of hardware pages; each file explains its fields at the top
- `TilesBlock.qml`, `ChartsBlock.qml`, `CardsBlock.qml`, `ShareBlock.qml`, `NoteBlock.qml`: numbers, graphs, lists, parts of a whole, text
- `DevicesBlock.qml`, `ThreadsBlock.qml`, `ProgramsBlock.qml`: tables of devices, of many equal parts, of programs
- `FansBlock.qml`, `HealthBlock.qml`, `UnlinkedBlock.qml`: for one kind of hardware only
Details at the side
- `InspectorFrame.qml`, `InspectorScroll.qml`: frame and scrolling
- `ProcessPanel.qml`, `ServicePanel.qml`, `DevicePanel.qml`, `DrivePanel.qml`: what is inside
Tables of programs
- `ProcessTable.qml`, `ProcessRow.qml`, `ProcessMenu.qml`, `ColumnHeader.qml`: the table
- `TableTools.qml`, `PageSearch.qml`, `LeftOut.qml`: filter, search, what is missing
Small pieces
- `Tile.qml`, `BigValue.qml`, `ChartCard.qml`, `Graph.qml`, `Meter.qml`: numbers and graphs
- `ReadingsCard.qml`, `ReadingsFold.qml`, `ReadingRows.qml`, `ReadingRow.qml`, `ReadingValue.qml`, `MoreReadings.qml`: lists of readings
- `Panel.qml`, `PanelBackground.qml`, `CardTitle.qml`, `Fold.qml`, `Pill.qml`, `SettingsCard.qml`, `SettingRow.qml`: surfaces and headings
- `PlainLabel.qml`, `SmallLabel.qml`, `AppIcon.qml`, `TopicIcon.qml`: text and icons
- `Sizes.qml`, `Tones.qml`: lengths and colours of the data
## Do not
- No `model:` made from live readings: a new array makes every row anew. Use fixed descriptions or a C++ model.
- No colour or font in a `model:`, and no `Loader` switched by one: the app crashes when the theme changes.
- Text from outside only in `PlainLabel` or `SmallLabel`; menus are `DesktopMenu`; lengths come from `Sizes.unit`.
## Done when
`run-app-tour.sh` shows the page without a QML error, and `steady` finds nothing that moved, wrapped or was made anew.
## Traps
- Qt 6.8 has no `Array.flatMap`; a new file must be listed in `app/CMakeLists.txt`.
- A list worked out anew rebuilds every row made from it, even when equal: make it from a text (`ProcessTable.shownNames`).
- A block that must disappear sets `shown`, not `visible`; `left`, `right` and the like are taken names of an Item.
Verified: 4b43bab3431e
