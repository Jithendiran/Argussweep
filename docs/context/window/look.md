# The look: colours, sizes, text, icons

## What it does
Small shared pieces that give all pages one look. Backgrounds, text, fonts and controls come from the desktop's theme; only the data
has colours of its own. The design to follow is `docs/design-mockup.html`; its values and app icons are placeholders.

## Sources
- `app/qml/Tones.qml`: the colour of each part of the computer, for light and dark
- `app/qml/Sizes.qml`: the unit of all lengths; grows with the desktop's font
- `app/qml/Panel.qml`: a card
- `app/qml/PanelBackground.qml`: its surface
- `app/qml/CardTitle.qml`: title and one sentence
- `app/qml/Fold.qml`: a heading that opens and closes; closed content does not exist
- `app/qml/Pill.qml`: one choice of a few
- `app/qml/Meter.qml`: a bar from 0 to 100
- `app/qml/PlainLabel.qml`: every text; never HTML
- `app/qml/SmallLabel.qml`: quiet text
- `app/qml/AppIcon.qml`: the icon of an app from the desktop's theme
- `app/qml/TopicIcon.qml`: the icon of a part of the computer on its colour
- `app/glyphs.cpp`: adds our drawings to the desktop's icon loader
- `app/glyphs.h`: its interface
- `app/glyphs/`: the drawings, 24 x 24, for what a theme does not have
- `docs/design-mockup.html`: the design

## Where things come from
| Thing | From |
|---|---|
| colour of data | `Tones.of("cpu")`; `Tones.level()` turns yellow from 85 % and red from 95 % |
| length | `Sizes.unit`: about one line of text. Kirigami's own unit is always 18 pixels and would cut large fonts |
| icon of a part | `Hardware.iconName(name)`: the theme's icon in `Hardware.themeIcons`, else our drawing `argussweep_NAME` |
| icon of one device | the code in `device.type` -> `Hardware.looks` -> glyph and tone |
| icon of an app | its menu entry: `AppNames`; no entry: "glyph:program" |

## Call stack
```
icon:   Hardware.iconName(name) -> Session::themedIcon(preferred, own) -> QIcon -> theme, or app/glyphs/ through KIconLoader
theme:  the user changes it -> KIconLoader::iconChanged -> Session.iconRevision -> every icon is looked up again
font:   Kirigami.Theme.defaultFont -> Sizes.wanted -> a moment later Sizes.unit
```

## Rules
- No colour or font inside a `model:`, and no Loader that a colour switches. While Kirigami tells all items about a new theme, making
  or deleting one ends the app with a crash. Name the tone in the description and look it up in the item.
- `Sizes.unit` changes a moment later (`Qt.callLater`) for the same reason.
- Every drawing in `app/glyphs/` needs the `ColorScheme-Text` style of the others, or it is dark on dark.
- A button shows what a click does: an open lock beside "Unlock". A closed lock marks a value that is protected.
- Texts from outside in KDE's own controls: `Session.formatter.plain(name)`.
- How something looks changes only after the owner chose from a mock-up.

## If something is wrong
| What you see | Look at |
|---|---|
| App crashes when the theme changes | the first rule |
| An icon is a plain sheet | neither the theme nor `app/glyphs/` has the name |
| An icon is invisible on dark | the style in its drawing |
| Text is cut with a large font | a length that does not come from `Sizes.unit` |
| Two parts have the same colour | `Tones.topics` |

## Tests
`app_clicks`: `ourDrawingsSurviveAnotherIconTheme()`, `theAppFollowsANewTheme()`, `everyPageSurvivesANewTheme()`,
`namesAreOnlyText()`; `test_models`: `appsHaveTheIconOfTheirMenuEntry()`.


Verified: 1dd50e7415b3
