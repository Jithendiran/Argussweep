// The services of the computer and of the user, as a list. What can be done with one is in service_actions.h.
#pragma once
#include "list_sync.h"
#include "session.h"

#include <qqmlintegration.h>

namespace argussweep::app {

struct ServiceRow {
    QString id, name, scope, state, detail, description;  // scope: "user", or "system" for one of the computer
    double memory = -1;  // negative: not known
    bool operator==(const ServiceRow &) const = default;
};
struct ServiceRowId {
    QString operator()(const ServiceRow &row) const { return row.id; }
};

class ServiceModel : public SyncedListModel<ServiceRow, ServiceRowId> {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString search MEMBER m_search WRITE setSearch NOTIFY optionsChanged)
    Q_PROPERTY(Show show MEMBER m_show WRITE setShow NOTIFY optionsChanged)
    Q_PROPERTY(Column sortColumn MEMBER m_column NOTIFY optionsChanged)
    Q_PROPERTY(bool descending MEMBER m_descending NOTIFY optionsChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    // How many there are of each, whatever the table shows now.
    Q_PROPERTY(int runningCount READ runningCount NOTIFY countsChanged)
    Q_PROPERTY(int pausedCount READ pausedCount NOTIFY countsChanged)
    Q_PROPERTY(int failedCount READ failedCount NOTIFY countsChanged)
    Q_PROPERTY(int allCount READ allCount NOTIFY countsChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadChanged)
    Q_PROPERTY(bool unavailable READ unavailable NOTIFY loadChanged)
public:
    enum Role { NameRole = Qt::UserRole, ScopeRole, StateRole, DetailRole, DescriptionRole, MemoryRole, RunningRole, FailedRole, PausedRole, TitleRole, IdRole };
    enum Show { Running, Paused, Failed, Everything };
    Q_ENUM(Show)
    enum Column { ByName, ByState, ByOwner, ByMemory };
    Q_ENUM(Column)

    explicit ServiceModel(QObject *parent = nullptr);
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;
    [[nodiscard]] int count() const { return int(rows().size()); }
    [[nodiscard]] int runningCount() const { return m_counts.running; }
    [[nodiscard]] int pausedCount() const { return m_counts.paused; }
    [[nodiscard]] int failedCount() const { return m_counts.failed; }
    [[nodiscard]] int allCount() const { return m_counts.all; }
    [[nodiscard]] bool loading() const { return m_status == client::ReadingStatus::Waiting; }
    [[nodiscard]] bool unavailable() const { return m_status == client::ReadingStatus::Failed; }
    void setSearch(const QString &text);
    void setShow(Show show);
    // Sorts by a column. A second time turns the order around.
    Q_INVOKABLE void sortBy(argussweep::app::ServiceModel::Column column);

Q_SIGNALS:
    void optionsChanged();
    void countChanged();
    void countsChanged();
    void loadChanged();

private:
    struct Counts {
        int running = 0, paused = 0, failed = 0, all = 0;
        bool operator==(const Counts &) const = default;
    };
    // Reads the session's services again and reports what is different.
    void update(bool refreshAll = false);
    Counts m_counts;
    QString m_search;
    Show m_show = Running;
    Column m_column = ByName;
    bool m_descending = false;
    client::ReadingStatus m_status = client::ReadingStatus::Waiting;
};

}  // namespace argussweep::app
