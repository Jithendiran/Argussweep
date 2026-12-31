#include "service_model.h"

#include <KLocalizedString>

using namespace Qt::StringLiterals;

namespace argussweep::app {
namespace {
constexpr QStringView kSuffix = u".service";  // every row is one: not worth reading each time

// Its processes are stopped for now, and can go on.
bool isPaused(const ServiceRow &row) { return row.state == u"Paused"; }
// It ended with an error.
bool isFailed(const ServiceRow &row) { return row.state == u"Failed"; }
// Also one that is starting, stopping or paused: it has processes.
bool isRunning(const ServiceRow &row) { return !isFailed(row) && row.state != u"Stopped" && row.state != u"Finished"; }

}  // namespace

ServiceModel::ServiceModel(QObject *parent) : SyncedListModel(parent)
{
    connect(&Session::instance(), &Session::devicesChanged, this, [this] { update(); });
    connect(Session::instance().settings(), &Settings::changed, this, [this] { update(true); });
    update();
}

void ServiceModel::setSearch(const QString &text)
{
    if (m_search == text)
        return;
    m_search = text;
    Q_EMIT optionsChanged();
    update();
}

void ServiceModel::setShow(Show show)
{
    m_show = show;
    Q_EMIT optionsChanged();
    update();
}

void ServiceModel::sortBy(Column column)
{
    m_descending = column == m_column ? !m_descending : column == ByMemory;
    m_column = column;
    Q_EMIT optionsChanged();
    update();
}

void ServiceModel::update(bool refreshAll)
{
    const int before = count();
    const QString query = m_search.trimmed();
    const Session &session = Session::instance();
    auto status = client::ReadingStatus::Waiting;
    const client::Device *const statusDevice = session.device(u"service:status");
    if (statusDevice != nullptr)
        if (const auto *reading = statusDevice->find(u"service.state"))
            status = reading->status;
    Counts counts;
    QList<ServiceRow> wanted;
    for (const client::Device &device : session.devices()) {
        if (device.kind != u"service")
            continue;
        if (statusDevice == nullptr)
            status = client::ReadingStatus::Ok;
        const auto text = [&](QStringView metric) {
            const client::Reading *reading = device.find(metric);
            return reading != nullptr && reading->status == client::ReadingStatus::Ok ? reading->value : QVariant();
        };
        ServiceRow row{device.id, device.name, device.parent, text(u"service.state").toString(), text(u"service.detail").toString(),
                       text(u"service.description").toString(), -1};
        if (const QVariant memory = text(u"service.memory"); memory.isValid())
            row.memory = memory.toDouble();
        if (row.state.isEmpty())
            continue;  // not answered yet
        ++counts.all;
        counts.running += isRunning(row) ? 1 : 0;
        counts.paused += isPaused(row) ? 1 : 0;
        counts.failed += isFailed(row) ? 1 : 0;
        if ((m_show == Running && !isRunning(row)) || (m_show == Failed && !isFailed(row)) || (m_show == Paused && !isPaused(row)))
            continue;
        if (query.isEmpty() || row.name.contains(query, Qt::CaseInsensitive) || row.description.contains(query, Qt::CaseInsensitive))
            wanted.append(std::move(row));
    }
    std::ranges::sort(wanted, [this](const ServiceRow &a, const ServiceRow &b) {
        const int order = m_column == ByState ? a.state.compare(b.state) : m_column == ByOwner ? b.scope.compare(a.scope) : m_column == ByMemory ? (a.memory > b.memory) - (a.memory < b.memory) : 0;
        if (order != 0)
            return m_descending ? order > 0 : order < 0;
        const int byName = a.name.compare(b.name, Qt::CaseInsensitive);
        if (byName != 0)
            return m_column == ByName && m_descending ? byName > 0 : byName < 0;
        return a.id < b.id;
    });
    sync(std::move(wanted), refreshAll);
    if (std::exchange(m_status, status) != status)
        Q_EMIT loadChanged();
    if (count() != before)
        Q_EMIT countChanged();
    if (std::exchange(m_counts, counts) != counts)
        Q_EMIT countsChanged();
}

QVariant ServiceModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const ServiceRow &row = rows()[index.row()];
    switch (role) {
    case Qt::DisplayRole:
    case TitleRole: return row.name.endsWith(kSuffix) ? row.name.chopped(kSuffix.size()) : row.name;
    case NameRole: return row.name;
    case ScopeRole: return row.scope;
    case StateRole: return row.state;
    case DetailRole: return row.detail;
    case DescriptionRole: return row.description;
    case MemoryRole: return row.memory < 0 ? u"—"_s : client::formatNumber(u"bytes", row.memory, Session::instance().settings()->units());
    case RunningRole: return isRunning(row);
    case FailedRole: return isFailed(row);
    case PausedRole: return isPaused(row);
    case IdRole: return row.id;
    }
    return {};
}

QHash<int, QByteArray> ServiceModel::roleNames() const
{
    return {{NameRole, "name"}, {TitleRole, "title"}, {ScopeRole, "scope"}, {StateRole, "state"}, {DetailRole, "detail"}, {DescriptionRole, "description"},
            {MemoryRole, "memory"}, {RunningRole, "running"}, {FailedRole, "failed"}, {PausedRole, "paused"}, {IdRole, "serviceId"}};
}

}  // namespace argussweep::app
