// Apps and processes: filtered, grouped, sorted.
#pragma once
#include "app_names.h"
#include "list_sync.h"
#include "session.h"

#include <optional>
#include <qqmlintegration.h>

namespace argussweep::app {

struct ProcessRow {
    bool group = false;
    bool open = false;      // a group whose processes are shown
    int depth = 0;
    int members = 0;        // processes in the group
    int locked = 0;         // those of them whose drive use Linux does not show
    int waiting = 0;        // those with no shares and speeds yet
    bool paused = false;    // one of them is paused
    bool oneUser = true;    // all of its processes belong to the same user
    int closed = 0;         // those whose open devices and connections Linux does not show
    QString app;            // key of the app
    QString name, icon;
    client::Process totals; // of one process, or added up for the group
    bool operator==(const ProcessRow &) const = default;
};
// The word for Linux's letter of a process's state, such as "Sleeping".
[[nodiscard]] QString stateWord(const QString &letter);

struct ProcessRowId {
    std::pair<QString, client::ProcessKey> operator()(const ProcessRow &row) const
    {
        return row.group ? std::pair{row.app, client::ProcessKey{}} : std::pair{QString(), row.totals.key};
    }
};

class ProcessModel : public SyncedListModel<ProcessRow, ProcessRowId> {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString search MEMBER m_search WRITE setSearch NOTIFY searchChanged)  // a signal of its own: the limit may depend on it
    Q_PROPERTY(Show show MEMBER m_show WRITE setShow NOTIFY optionsChanged)
    // The id of a drive, network adapter or graphics device: only the processes that use it, with their figures for it
    // alone. Empty: all processes, with their totals.
    Q_PROPERTY(QString device MEMBER m_device WRITE setDevice NOTIFY optionsChanged)
    Q_PROPERTY(bool grouped MEMBER m_grouped WRITE setGrouped NOTIFY optionsChanged)
    Q_PROPERTY(Column sortColumn MEMBER m_column WRITE setSortColumn NOTIFY optionsChanged)
    Q_PROPERTY(bool descending MEMBER m_descending NOTIFY optionsChanged)
    Q_PROPERTY(bool holdOrder MEMBER m_holdOrder WRITE setHoldOrder NOTIFY optionsChanged)
    Q_PROPERTY(int limit MEMBER m_limit WRITE setLimit NOTIFY optionsChanged)  // show only the first rows; 0: all
    Q_PROPERTY(int processCount MEMBER m_processCount NOTIFY countChanged)
    Q_PROPERTY(int rowsTotal MEMBER m_rowsTotal NOTIFY countChanged)  // rows there would be without a limit
    // Programs of other users of which Linux shows neither drive use, connections nor open devices.
    Q_PROPERTY(QString lockedText READ lockedText CONSTANT)  // what a cell says when only the administrator may see it
    Q_PROPERTY(int lockedCount MEMBER m_lockedCount NOTIFY countChanged)
    // For the last line of a table: by the name of the column, {text, number, help}. Only columns that can be added up
    // truthfully are here; for shared memory it is what the whole computer uses.
    Q_PROPERTY(QVariantMap totals READ totals NOTIFY totalsChanged)
public:
    enum Role { IsGroupRole = Qt::UserRole, OpenRole, DepthRole, MembersRole, AppRole, NameRole, IconRole, PidRole, StartRole, UserRole,
                CpuRole, CpuNumberRole, MemoryRole, ReadRole, WriteRole, GpuRole, ThreadsRole, PausedRole, MineRole, FlagsRole, MemoryShareRole,
                SwapRole, ReadTotalRole, WriteTotalRole, GpuMemoryRole, ReceiveRole, SendRole, ConnectionsRole, OpenFilesRole, NiceRole, PriorityRole, StateRole, MemoryReadRole,
                GpuReservedRole, GpuSharedRole };
    enum Column { ByName, ByPid, ByUser, ByCpu, ByMemory, ByRead, ByWrite, ByGpu, ByThreads,
                  BySwap, ByReadTotal, ByWriteTotal, ByGpuMemory, ByReceive, BySend, ByConnections, ByOpenFiles, ByPriority, ByState, ByMemoryRead, ByGpuReserved, ByGpuShared };
    Q_ENUM(Column)
    // The Uses… entries: only the processes that use that part of the computer.
    enum Show { Everything, Mine, WithApps, KernelThreads, UsesSwap, UsesDrives, UsesNetwork, UsesGraphics, UsesNpu, UsesMedia };
    Q_ENUM(Show)

    explicit ProcessModel(QObject *parent = nullptr);
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] static QString lockedText();
    [[nodiscard]] const QVariantMap &totals() const { return m_totals; }
    void setSearch(const QString &text);
    void setShow(Show show);
    void setDevice(const QString &device);
    void setGrouped(bool grouped);
    void setHoldOrder(bool hold);
    void setLimit(int rows);
    void setSortColumn(Column column);
    // The first click sorts numbers from high to low and names from A to Z; the next click turns the order around.
    Q_INVOKABLE void sortBy(argussweep::app::ProcessModel::Column column);
    // Opens or closes the app of a row, so that its processes are listed below it.
    Q_INVOKABLE void toggleGroup(const QString &app);
    // The processes behind a row, for actions on it: one, or all of an app. None for a collection such as "Background
    // services": ending all of them would end the desktop session.
    Q_INVOKABLE [[nodiscard]] QVariantList keysOf(int row) const;

Q_SIGNALS:
    void searchChanged();
    void optionsChanged();
    void countChanged();
    void totalsChanged();

private:
    // Reads the session's processes again and reports what is different.
    void update(bool refreshAll = false);
    // After a new option: the rows follow, and QML is told.
    void optionChanged();
    // Remembers which processes play or record at this moment.
    void findMediaUsers();
    // The ids under which processes report the chosen device: a drive also stands for its volumes.
    [[nodiscard]] QSet<QString> idsOfDevice() const;
    // The process as it uses the chosen device; nothing when it does not use it.
    [[nodiscard]] std::optional<client::Process> onDevice(const client::Process &process) const;
    // Whether a process passes the chosen filter and what is typed: a name, an app, an ID or a user.
    [[nodiscard]] bool matches(const client::Process &process, const AppName &app, const QString &query) const;
    // The text of one column of a row, with the user's units.
    [[nodiscard]] QString columnText(const ProcessRow &row, int role) const;
    // Sorts the rows; the processes of an opened app stay below it.
    void order(QList<ProcessRow> &wanted) const;
    // The graphics device the table speaks of: the chosen one, or the only one there is; empty when there is no such one.
    [[nodiscard]] QString graphicsDevice() const;
    // The last line of the table, from the sum of the processes it shows.
    void addTotals(const client::Process &sum);

    mutable AppNames m_names;  // only remembers answers
    QString m_search;
    Show m_show = Everything;
    bool m_grouped = true;
    bool m_descending = true;
    bool m_holdOrder = false;
    Column m_column = ByCpu;
    QSet<QString> m_openGroups;
    QSet<QString> m_collapsedSearchGroups;
    QSet<quint32> m_mediaUsers;  // processes that play, record or film right now
    QString m_device;
    QSet<QString> m_deviceIds;   // a drive is used through its volumes
    QVariantMap m_totals;
    int m_processCount = 0;
    int m_rowsTotal = 0;
    int m_lockedCount = 0;
    int m_limit = 0;
    quint32 m_me;
    double m_physicalMemory;
    int m_cpuThreads;
};

}  // namespace argussweep::app
