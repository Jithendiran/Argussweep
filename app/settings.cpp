#include "settings.h"

#include "core/constants.h"

#include <KConfigGroup>
#include <QLocale>
#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

namespace argussweep::app {
namespace {

const QString kGeneral = u"General"_s, kColumns = u"Columns"_s, kWidths = u"ColumnWidths"_s;
constexpr int kWidestColumn = 2000;  // pixels; a settings file is not trusted to be sensible

struct ChoiceInfo {
    const char *key;
    int values;  // how many entries its list has
};
constexpr int kUnits = 3, kSizes = 5, kTemperatures = 3, kFrequencies = 3;
constexpr std::array<ChoiceInfo, Settings::ChoiceCount> kChoices{{
    {"MemoryUnit", kUnits}, {"MemorySize", kSizes},
    {"StorageUnit", kUnits}, {"StorageSize", kSizes},
    {"DriveSpeedUnit", kUnits}, {"DriveSpeedSize", kSizes},
    {"NetworkSpeedUnit", kUnits}, {"NetworkSpeedSize", kSizes},
    {"Temperature", kTemperatures}, {"Frequency", kFrequencies},
}};

// What applies until the user chooses.
int defaultChoice(Settings::Choice choice)
{
    switch (choice) {
    case Settings::NetworkSpeedUnit: return static_cast<int>(client::DataUnit::Bits);
    case Settings::Temperature:  // follows the country set in the desktop
        return static_cast<int>(QLocale().measurementSystem() == QLocale::ImperialUSSystem ? client::TemperatureUnit::Fahrenheit
                                                                                          : client::TemperatureUnit::Celsius);
    default: return 0;
    }
}

}  // namespace

Settings::Settings(KSharedConfig::Ptr config, QObject *parent) : QObject(parent), m_config(std::move(config))
{
    const KConfigGroup group = m_config->group(kGeneral);
    m_intervalMs = std::clamp(group.readEntry("IntervalMs", int(kDefaultIntervalMs)), int(kMinIntervalMs), int(kMaxIntervalMs));
    m_historySeconds = std::clamp(group.readEntry("HistorySeconds", kDefaultHistorySeconds), kMinHistorySeconds, kMaxHistorySeconds);
    m_lockMinutes = std::clamp(group.readEntry("LockMinutes", kDefaultLockMinutes), kMinLockMinutes, kMaxLockMinutes);
    m_cpuPerThread = group.readEntry("CpuPerThread", false);
    m_columnTotals = group.readEntry("ColumnTotals", false);
    m_grouped = group.readEntry("Grouped", true);
    m_sidebarCollapsed = group.readEntry("SidebarCollapsed", false);
    m_hardwareFolded = group.readEntry("HardwareFolded", false);
    const KConfigGroup columns = m_config->group(kColumns), widths = m_config->group(kWidths);
    for (const QString &table : columns.keyList())
        if (const QStringList chosen = columns.readEntry(table, QStringList()); !chosen.isEmpty())
            m_columns.insert(table, chosen);
    for (const QString &column : widths.keyList())
        if (const int width = widths.readEntry(column, 0); width > 0 && width <= kWidestColumn)
            m_columnWidths.insert(column, width);
    for (int i = 0; i < ChoiceCount; ++i) {
        const int fallback = defaultChoice(static_cast<Choice>(i));
        const int value = group.readEntry(kChoices[std::size_t(i)].key, fallback);
        m_choices.append(value >= 0 && value < kChoices[std::size_t(i)].values ? value : fallback);
    }
    apply();
}

void Settings::apply()
{
    const auto data = [this](Choice unit) {
        return client::DataFormat{static_cast<client::DataUnit>(m_choices[unit]), static_cast<client::Magnitude>(m_choices[unit + 1])};
    };
    m_units = {.memory = data(MemoryUnit), .storage = data(StorageUnit), .driveSpeed = data(DriveSpeedUnit), .networkSpeed = data(NetworkSpeedUnit),
               .temperature = static_cast<client::TemperatureUnit>(m_choices[Temperature]),
               .frequency = static_cast<client::FrequencyUnit>(m_choices[Frequency])};
}

template <typename T>
void Settings::store(T &member, T value, const char *key, void (Settings::*notify)())
{
    if (value == member)
        return;
    member = value;
    KConfigGroup group = m_config->group(kGeneral);
    group.writeEntry(key, value);
    group.sync();
    Q_EMIT (this->*notify)();
}

void Settings::setIntervalMs(int value) { store(m_intervalMs, std::clamp(value, int(kMinIntervalMs), int(kMaxIntervalMs)), "IntervalMs", &Settings::changed); }
void Settings::setHistorySeconds(int value) { store(m_historySeconds, std::clamp(value, kMinHistorySeconds, kMaxHistorySeconds), "HistorySeconds", &Settings::historySecondsChanged); }
void Settings::setLockMinutes(int value) { store(m_lockMinutes, std::clamp(value, kMinLockMinutes, kMaxLockMinutes), "LockMinutes", &Settings::lockMinutesChanged); }
void Settings::setCpuPerThread(bool value) { store(m_cpuPerThread, value, "CpuPerThread", &Settings::changed); }
void Settings::setColumnTotals(bool value) { store(m_columnTotals, value, "ColumnTotals", &Settings::changed); }
void Settings::setGrouped(bool value) { store(m_grouped, value, "Grouped", &Settings::changed); }
void Settings::setSidebarCollapsed(bool value) { store(m_sidebarCollapsed, value, "SidebarCollapsed", &Settings::sidebarChanged); }
void Settings::setHardwareFolded(bool value) { store(m_hardwareFolded, value, "HardwareFolded", &Settings::sidebarChanged); }

void Settings::setChoice(int choice, int value)
{
    if (choice < 0 || choice >= ChoiceCount || value < 0 || value >= kChoices[std::size_t(choice)].values || value == m_choices[choice])
        return;
    int kept = m_choices[choice];
    m_choices[choice] = value;
    apply();
    store(kept, value, kChoices[std::size_t(choice)].key, &Settings::changed);
}

void Settings::setColumns(const QString &table, const QStringList &columns)
{
    if (table.isEmpty() || columns == m_columns.value(table).toStringList())
        return;
    KConfigGroup group = m_config->group(kColumns);
    if (columns.isEmpty()) {
        m_columns.remove(table);
        group.deleteEntry(table);
    } else {
        m_columns.insert(table, columns);
        group.writeEntry(table, columns);
    }
    group.sync();
    Q_EMIT columnsChanged();
}

void Settings::setColumnWidth(const QString &table, const QString &column, int width)
{
    const QString key = table + u'/' + column;
    width = std::clamp(width, 0, kWidestColumn);
    if (table.isEmpty() || width == m_columnWidths.value(key, 0).toInt())
        return;
    KConfigGroup group = m_config->group(kWidths);
    if (width == 0) {
        m_columnWidths.remove(key);
        group.deleteEntry(key);
    } else {
        m_columnWidths.insert(key, width);
        group.writeEntry(key, width);
    }
    group.sync();
    Q_EMIT columnsChanged();
}

void Settings::resetColumns(const QString &table)
{
    const QStringList dragged = m_columnWidths.keys();
    for (const QString &key : dragged)
        if (key.startsWith(table + u'/'))
            setColumnWidth(table, key.sliced(table.size() + 1), 0);
    setColumns(table, {});
}

}  // namespace argussweep::app
