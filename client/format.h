// Numbers as text for people. Uses the language and number settings of the desktop.
#pragma once
#include "client/types.h"

namespace argussweep::client {

// How amounts of data are written: 1 KiB = 1024 bytes, 1 kB = 1000 bytes, or 1 kbit = 1000 bits.
enum class DataUnit { Binary, Decimal, Bits };
enum class Magnitude { Automatic, Kilo, Mega, Giga, Tera };
enum class TemperatureUnit { Celsius, Fahrenheit, Kelvin };
enum class FrequencyUnit { Automatic, Megahertz, Gigahertz };

struct DataFormat {
    DataUnit unit = DataUnit::Binary;
    Magnitude size = Magnitude::Automatic;
};

struct UnitChoices {
    DataFormat memory{}, storage{}, driveSpeed{};
    DataFormat networkSpeed{DataUnit::Bits};  // like internet providers do
    TemperatureUnit temperature = TemperatureUnit::Celsius;
    FrequencyUnit frequency = FrequencyUnit::Automatic;
};

// The units of the service ("bytes" is memory, "bytes/s" is a drive), and two that only programs showing values use:
// "data-bytes" for amounts on drives and networks, "net-bytes/s" for network speed.
[[nodiscard]] QString formatNumber(QStringView unit, double value, const UnitChoices &choices = {});
// Also covers readings without a value: "Waiting…", "Needs administrator access" ...
[[nodiscard]] QString formatReading(const Reading &reading, const MetricInfo &info, const UnitChoices &choices = {});
// The unit above that a reading of this kind is shown in, by what it measures.
[[nodiscard]] QString shownUnit(const MetricInfo &info);
// One cell of the list "limits" of a process, which the service writes as "8 MiB", "60151", "30 s" or words: the size
// in the user's memory unit and the number as the language groups it.
[[nodiscard]] QString formatLimit(const QString &cell, const UnitChoices &choices = {});
// A time in its two largest parts, such as "3 d 4 h".
[[nodiscard]] QString formatDuration(double seconds);
// "MiB", "MB/s" or "Mbit/s". Without a size: the smallest one, "B" or "bit".
[[nodiscard]] QString dataSymbol(DataUnit unit, Magnitude size, bool perSecond = false);
// The top of a graph: the next round number, in the unit on screen, that is not below `value`. In the unit of `value`.
[[nodiscard]] double niceCeiling(QStringView unit, double value, const UnitChoices &choices = {});

}  // namespace argussweep::client
