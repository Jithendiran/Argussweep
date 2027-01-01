// The unit choices as the settings file keeps them, in its group "General": one number each. The window writes them; the
// window and the command line read them, so that both write a value the same way.
#pragma once
#include "client/format.h"

#include <KConfigGroup>
#include <QList>

namespace argussweep::client {

// In this order: memory unit and size, drive and file sizes (unit, size), drive speed (unit, size), network speed
// (unit, size), temperature, frequency. app::Settings::Choice names them.
inline constexpr int kUnitSettings = 10;

// The name of a choice in the file.
[[nodiscard]] const char *unitKey(int setting);
// True for a number that the list of this choice has.
[[nodiscard]] bool isUnitValue(int setting, int value);
// Every choice of the file; one that is missing or makes no sense is the one that applies until the user chooses.
[[nodiscard]] QList<int> readUnitSettings(const KConfigGroup &general);
// What the formatter uses, from `settings` as readUnitSettings() gives them.
[[nodiscard]] UnitChoices unitChoices(const QList<int> &settings);

}  // namespace argussweep::client
