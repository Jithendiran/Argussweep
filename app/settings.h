// The user's choices, saved in ~/.config/argussweeprc. Colours, fonts, icons and language are not here:
// they come from the desktop's own settings.
#pragma once
#include "client/format.h"

#include <KSharedConfig>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <qqmlintegration.h>

namespace argussweep::app {

class Settings : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Use Session.settings")
    Q_PROPERTY(int intervalMs READ intervalMs WRITE setIntervalMs NOTIFY changed)
    Q_PROPERTY(int historySeconds READ historySeconds WRITE setHistorySeconds NOTIFY historySecondsChanged)
    Q_PROPERTY(int minHistorySeconds READ minHistorySeconds CONSTANT)
    Q_PROPERTY(int maxHistorySeconds READ maxHistorySeconds CONSTANT)
    Q_PROPERTY(int lockMinutes READ lockMinutes WRITE setLockMinutes NOTIFY lockMinutesChanged)
    Q_PROPERTY(bool cpuPerThread READ cpuPerThread WRITE setCpuPerThread NOTIFY changed)
    Q_PROPERTY(bool columnTotals READ columnTotals WRITE setColumnTotals NOTIFY changed)
    // Every table of processes: one row for each app, or one for each process.
    Q_PROPERTY(bool grouped READ grouped WRITE setGrouped NOTIFY changed)
    Q_PROPERTY(bool sidebarCollapsed READ sidebarCollapsed WRITE setSidebarCollapsed NOTIFY sidebarChanged)
    Q_PROPERTY(bool hardwareFolded READ hardwareFolded WRITE setHardwareFolded NOTIFY sidebarChanged)
    // By the name of the table: the columns the user chose. A table that is not here: as many as fit, chosen by the app.
    Q_PROPERTY(QVariantMap columns READ columns NOTIFY columnsChanged)
    // Widths the user dragged, in pixels, by "table/column".
    Q_PROPERTY(QVariantMap columnWidths READ columnWidths NOTIFY columnsChanged)
    // The unit choices, one number each, in the order of Choice.
    Q_PROPERTY(QList<int> choices READ choices NOTIFY changed)
public:
    static constexpr int kMinHistorySeconds = 10, kDefaultHistorySeconds = 60, kMaxHistorySeconds = 300;
    static constexpr int kMinLockMinutes = 1, kDefaultLockMinutes = 3, kMaxLockMinutes = 10;

    // Each value is the number of an entry of the matching list in client/format.h.
    enum Choice {
        MemoryUnit, MemorySize,
        StorageUnit, StorageSize,
        DriveSpeedUnit, DriveSpeedSize,
        NetworkSpeedUnit, NetworkSpeedSize,
        Temperature, Frequency,
        ChoiceCount,  // as many as client::kUnitSettings, in the same order
    };
    Q_ENUM(Choice)

    // Reads the file. A value that makes no sense becomes the nearest one that does.
    explicit Settings(KSharedConfig::Ptr config, QObject *parent = nullptr);

    [[nodiscard]] int intervalMs() const { return m_intervalMs; }
    [[nodiscard]] int historySeconds() const { return m_historySeconds; }
    [[nodiscard]] int minHistorySeconds() const { return kMinHistorySeconds; }
    [[nodiscard]] int maxHistorySeconds() const { return kMaxHistorySeconds; }
    [[nodiscard]] int lockMinutes() const { return m_lockMinutes; }
    [[nodiscard]] bool cpuPerThread() const { return m_cpuPerThread; }
    [[nodiscard]] bool columnTotals() const { return m_columnTotals; }
    [[nodiscard]] bool grouped() const { return m_grouped; }
    [[nodiscard]] bool sidebarCollapsed() const { return m_sidebarCollapsed; }
    [[nodiscard]] bool hardwareFolded() const { return m_hardwareFolded; }
    [[nodiscard]] const QVariantMap &columns() const { return m_columns; }
    [[nodiscard]] const QVariantMap &columnWidths() const { return m_columnWidths; }
    [[nodiscard]] const QList<int> &choices() const { return m_choices; }
    [[nodiscard]] const client::UnitChoices &units() const { return m_units; }

    // Each setter saves at once and tells the pages. A number out of range becomes the nearest allowed one.
    void setIntervalMs(int value);
    void setHistorySeconds(int value);
    void setLockMinutes(int value);
    void setCpuPerThread(bool value);
    void setColumnTotals(bool value);
    void setGrouped(bool value);
    void setSidebarCollapsed(bool value);
    void setHardwareFolded(bool value);

    // The columns one table shows from now on. An empty list: the app chooses again.
    Q_INVOKABLE void setColumns(const QString &table, const QStringList &columns);
    // The width of one column of one table. 0: as wide as the app would make it.
    Q_INVOKABLE void setColumnWidth(const QString &table, const QString &column, int width);
    // Forgets the columns and widths of one table.
    Q_INVOKABLE void resetColumns(const QString &table);
    // Changes one unit. Ignores values that the lists do not have.
    Q_INVOKABLE void setChoice(int choice, int value);

Q_SIGNALS:
    void changed();
    void historySecondsChanged();
    void lockMinutesChanged();
    void sidebarChanged();
    void columnsChanged();

private:
    // Keeps and saves a value that is new, then emits `notify`.
    template <typename T>
    void store(T &member, T value, const char *key, void (Settings::*notify)());
    // Turns the numbers of the choices into what the formatter uses.
    void apply();

    KSharedConfig::Ptr m_config;
    int m_intervalMs, m_historySeconds, m_lockMinutes;
    bool m_cpuPerThread, m_columnTotals, m_grouped, m_sidebarCollapsed, m_hardwareFolded;
    QList<int> m_choices;
    QVariantMap m_columns, m_columnWidths;
    client::UnitChoices m_units;
};

}  // namespace argussweep::app
