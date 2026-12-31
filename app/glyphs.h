// The app's own drawings: small line drawings ("glyphs") as icon names every control understands, and the app's icon.
#pragma once
#include <QIcon>

namespace argussweep::app {

// Call once, after QApplication exists. From then on "argussweep_NAME" is an icon name, in the colours of the desktop.
void addGlyphs();

// The icon of the installed app; the same picture from inside the program while it is not installed.
[[nodiscard]] QIcon windowIcon();

}  // namespace argussweep::app
