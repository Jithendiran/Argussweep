#include "client/unit_settings.h"

#include <QLocale>
#include <array>

namespace argussweep::client {
namespace {

struct UnitSetting {
    const char *key;
    int values;  // how many entries its list in format.h has
};
constexpr int kUnits = 3, kSizes = 5, kTemperatures = 3, kFrequencies = 3;
constexpr std::array<UnitSetting, kUnitSettings> kSettings{{
    {"MemoryUnit", kUnits}, {"MemorySize", kSizes},
    {"StorageUnit", kUnits}, {"StorageSize", kSizes},
    {"DriveSpeedUnit", kUnits}, {"DriveSpeedSize", kSizes},
    {"NetworkSpeedUnit", kUnits}, {"NetworkSpeedSize", kSizes},
    {"Temperature", kTemperatures}, {"Frequency", kFrequencies},
}};
constexpr int kNetworkSpeedUnit = 6, kTemperature = 8;

// What applies until the user chooses.
int defaultValue(int setting)
{
    if (setting == kNetworkSpeedUnit)
        return static_cast<int>(DataUnit::Bits);
    if (setting == kTemperature)  // follows the country set in the desktop
        return static_cast<int>(QLocale().measurementSystem() == QLocale::ImperialUSSystem ? TemperatureUnit::Fahrenheit
                                                                                          : TemperatureUnit::Celsius);
    return 0;
}

}  // namespace

const char *unitKey(int setting) { return kSettings.at(static_cast<std::size_t>(setting)).key; }

bool isUnitValue(int setting, int value)
{
    return setting >= 0 && setting < kUnitSettings && value >= 0 && value < kSettings[static_cast<std::size_t>(setting)].values;
}

QList<int> readUnitSettings(const KConfigGroup &general)
{
    QList<int> settings;
    for (int i = 0; i < kUnitSettings; ++i) {
        const int value = general.readEntry(unitKey(i), defaultValue(i));
        settings.append(isUnitValue(i, value) ? value : defaultValue(i));
    }
    return settings;
}

UnitChoices unitChoices(const QList<int> &settings)
{
    const auto data = [&settings](int unit) {
        return DataFormat{static_cast<DataUnit>(settings[unit]), static_cast<Magnitude>(settings[unit + 1])};
    };
    return {.memory = data(0), .storage = data(2), .driveSpeed = data(4), .networkSpeed = data(kNetworkSpeedUnit),
            .temperature = static_cast<TemperatureUnit>(settings[kTemperature]), .frequency = static_cast<FrequencyUnit>(settings[9])};
}

}  // namespace argussweep::client
