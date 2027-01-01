#include "process_model.h"

#include <KLocalizedString>
#include <cmath>
#include <functional>
#include <thread>
#include <tuple>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace argussweep::app {
namespace {

// Shows which process started which: a process goes under its parent, one step deeper. Siblings keep the order given.
void nestByParent(QList<ProcessRow> &members)
{
    QHash<quint32, int> at;
    for (int i = 0; i < members.size(); ++i)
        at.insert(members[i].totals.key.pid, i);
    QList<QList<int>> below(members.size());
    QList<int> roots;
    for (int i = 0; i < members.size(); ++i) {
        const auto parent = at.constFind(members[i].totals.parent);
        if (parent != at.cend() && *parent != i)
            below[*parent].append(i);
        else
            roots.append(i);
    }
    QList<ProcessRow> out;
    out.reserve(members.size());
    QList<bool> placed(members.size(), false);
    const std::function<void(int, int)> place = [&](int index, int depth) {
        if (placed[index])
            return;
        placed[index] = true;
        members[index].depth = depth;
        out.append(members[index]);
        for (const int child : below[index])
            place(child, depth + 1);
    };
    for (const int root : roots)
        place(root, 1);
    for (int i = 0; i < members.size(); ++i)  // processes that name each other as parent: shown at the top
        place(i, 1);
    members = std::move(out);
}

// Adds the use of one process to the sum of its app.
void add(client::Process &sum, const client::Process &process)
{
    sum.cpu += process.cpu;
    sum.memory += process.memory;
    sum.read += process.read;
    sum.write += process.write;
    sum.gpu = std::min(100.0, sum.gpu + process.gpu);
    sum.threads += process.threads;
    sum.flags |= process.flags;
    sum.swap += process.swap;
    sum.readTotal += process.readTotal;
    sum.writeTotal += process.writeTotal;
    sum.gpuMemory += process.gpuMemory;
    sum.gpuReserved += process.gpuReserved;
    sum.gpuShared += process.gpuShared;
    sum.gpuSplit = sum.gpuSplit || process.gpuSplit;
    sum.connections += process.connections;
    sum.receive += process.receive;
    sum.send += process.send;
    sum.openFiles += process.openFiles;
    sum.memoryRead += process.memoryRead;
}

// Negative, zero or positive, like QString::compare. Where many processes have the same speed (mostly none), what
// they have moved since they started decides.
int compare(const ProcessRow &a, const ProcessRow &b, ProcessModel::Column column)
{
    const auto numbers = [](const auto &x, const auto &y) { return x < y ? -1 : y < x ? 1 : 0; };
    const client::Process &p = a.totals, &q = b.totals;
    switch (column) {
    case ProcessModel::ByName: break;
    case ProcessModel::ByPid: return numbers(p.key.pid, q.key.pid);
    case ProcessModel::ByUser: return userName(p.user).compare(userName(q.user));
    case ProcessModel::ByCpu: return numbers(p.cpu, q.cpu);
    case ProcessModel::ByMemory: return numbers(p.memory, q.memory);
    case ProcessModel::ByThreads: return numbers(p.threads, q.threads);
    case ProcessModel::BySwap: return numbers(p.swap, q.swap);
    case ProcessModel::ByRead: return numbers(std::tie(p.read, p.write, p.readTotal), std::tie(q.read, q.write, q.readTotal));
    case ProcessModel::ByWrite: return numbers(std::tie(p.write, p.read, p.writeTotal), std::tie(q.write, q.read, q.writeTotal));
    case ProcessModel::ByReadTotal: return numbers(p.readTotal, q.readTotal);
    case ProcessModel::ByWriteTotal: return numbers(p.writeTotal, q.writeTotal);
    case ProcessModel::ByGpu: return numbers(std::tie(p.gpu, p.gpuMemory), std::tie(q.gpu, q.gpuMemory));
    case ProcessModel::ByGpuMemory: return numbers(p.gpuMemory, q.gpuMemory);
    case ProcessModel::ByGpuReserved: return numbers(std::tie(p.gpuReserved, p.gpuMemory), std::tie(q.gpuReserved, q.gpuMemory));
    case ProcessModel::ByGpuShared: return numbers(std::tie(p.gpuShared, p.gpuMemory), std::tie(q.gpuShared, q.gpuMemory));
    case ProcessModel::ByReceive: return numbers(std::tie(p.receive, p.send, p.connections), std::tie(q.receive, q.send, q.connections));
    case ProcessModel::BySend: return numbers(std::tie(p.send, p.receive, p.connections), std::tie(q.send, q.receive, q.connections));
    case ProcessModel::ByConnections: return numbers(p.connections, q.connections);
    case ProcessModel::ByOpenFiles: return numbers(p.openFiles, q.openFiles);
    case ProcessModel::ByPriority: return numbers(p.nice, q.nice);
    case ProcessModel::ByState: return p.state.compare(q.state);
    case ProcessModel::ByMemoryRead: return numbers(std::tie(p.memoryRead, p.memory), std::tie(q.memoryRead, q.memory));
    }
    return a.name.compare(b.name, Qt::CaseInsensitive);
}

// Names start at A; with numbers the largest is wanted first.
bool descendsFirst(ProcessModel::Column column)
{
    return column != ProcessModel::ByName && column != ProcessModel::ByUser && column != ProcessModel::ByPid && column != ProcessModel::ByState
           && column != ProcessModel::ByPriority;  // a small "nice" number is a high priority
}

}  // namespace

QString stateWord(const QString &letter)
{
    if (letter == u"R") return i18nc("state of a process", "Running");
    if (letter == u"S") return i18nc("state of a process", "Sleeping");
    if (letter == u"D") return i18nc("state of a process", "Waiting for a device");
    if (letter == u"I") return i18nc("state of a process", "Idle");
    if (letter == u"T") return i18nc("state of a process", "Paused");
    if (letter == u"t") return i18nc("state of a process", "Stopped by a debugger");
    if (letter == u"Z") return i18nc("state of a process", "Ended");
    return u"—"_s;
}

ProcessModel::ProcessModel(QObject *parent)
    : SyncedListModel(parent), m_me(getuid()), m_physicalMemory(std::max(1.0, double(sysconf(_SC_PHYS_PAGES)) * double(sysconf(_SC_PAGESIZE)))), m_cpuThreads(int(std::max(1U, std::thread::hardware_concurrency())))
{
    connect(&Session::instance(), &Session::processesChanged, this, [this] { update(); });
    connect(Session::instance().settings(), &Settings::changed, this, [this] { update(true); });
    connect(&Session::instance(), &Session::devicesChanged, this, [this] {
        // A drive can be mounted or removed while its page is open.
        if (m_show == UsesMedia || (!m_device.isEmpty() && idsOfDevice() != m_deviceIds))
            update();
    });
    update();
}

void ProcessModel::optionChanged()
{
    Q_EMIT optionsChanged();
    update();
}

void ProcessModel::setSearch(const QString &text)
{
    if (m_search == text)
        return;
    const QString previous = m_search.trimmed();
    m_search = text;
    Q_EMIT searchChanged();
    if (previous != text.trimmed()) {
        m_collapsedSearchGroups.clear();
        update();
    }
}
void ProcessModel::setShow(Show show) { m_show = show; optionChanged(); }
void ProcessModel::setDevice(const QString &device)
{
    if (device != m_device) {
        m_device = device;
        optionChanged();
    }
}
void ProcessModel::setGrouped(bool grouped) { m_grouped = grouped; optionChanged(); }
void ProcessModel::setLimit(int rows)
{
    if (rows != m_limit) {
        m_limit = rows;
        optionChanged();
    }
}
void ProcessModel::setHoldOrder(bool hold)
{
    m_holdOrder = hold;
    Q_EMIT optionsChanged();
}

void ProcessModel::sortBy(Column column)
{
    m_descending = column == m_column ? !m_descending : descendsFirst(column);
    m_column = column;
    const bool hold = std::exchange(m_holdOrder, false);  // the pointer is on the heading: this order change is wanted
    optionChanged();
    m_holdOrder = hold;
}

void ProcessModel::setSortColumn(Column column)
{
    if (column != m_column) {
        m_column = column;
        m_descending = descendsFirst(column);
        optionChanged();
    }
}

void ProcessModel::toggleGroup(const QString &app)
{
    if (m_search.trimmed().isEmpty()) {
        if (!m_openGroups.remove(app))
            m_openGroups.insert(app);
    } else if (!m_collapsedSearchGroups.remove(app)) {
        m_collapsedSearchGroups.insert(app);
    }
    const bool held = std::exchange(m_holdOrder, true);
    update();
    m_holdOrder = held;
}

void ProcessModel::findMediaUsers()
{
    m_mediaUsers.clear();
    for (const client::Device &device : Session::instance().devices())
        if (const client::Reading *pid = device.find(u"media.pid"); pid != nullptr && pid->status == client::ReadingStatus::Ok)
            m_mediaUsers.insert(quint32(pid->value.toDouble()));
}

QSet<QString> ProcessModel::idsOfDevice() const
{
    if (!m_device.startsWith(u"disk:"))
        return {m_device};
    QSet<QString> ids;
    for (const client::Device &device : Session::instance().devices())
        if (device.kind == u"volume" && device.parent == m_device)
            ids.insert(device.id);
    return ids;
}

std::optional<client::Process> ProcessModel::onDevice(const client::Process &process) const
{
    if (m_device.isEmpty())
        return process;
    client::Process own = process;
    own.uses.removeIf([this](const client::DeviceUse &use) { return !m_deviceIds.contains(use.device); });
    if (own.uses.isEmpty())
        return std::nullopt;
    double first = 0, second = 0;
    quint32 count = 0;
    for (const client::DeviceUse &use : own.uses) {
        first += use.first;
        second += use.second;
        count += use.count;
    }
    if (m_device.startsWith(u"net:")) {
        own.receive = first;
        own.send = second;
        own.connections = count;
    } else if (m_device.startsWith(u"gpu:")) {
        own.gpu = first;
        own.gpuMemory = quint64(second);
        const QString parts = u"gpu-memory:"_s + m_device.sliced(4);  // behind "gpu:"
        own.gpuReserved = own.gpuShared = 0;
        own.gpuSplit = false;
        for (const client::DeviceUse &use : process.uses)
            if (use.device == parts) {
                own.gpuReserved = quint64(use.first);
                own.gpuShared = quint64(use.second);
                own.gpuSplit = true;
            }
    } else {
        own.openFiles = count;  // drive speeds stay the totals: Linux does not count them drive by drive
    }
    return own;
}

bool ProcessModel::matches(const client::Process &process, const AppName &app, const QString &query) const
{
    const auto has = [&](client::ProcessFlag flag) { return (process.flags & flag) != 0; };
    bool chosen = true;
    switch (m_show) {
    case Everything: break;
    case Mine: chosen = process.user == m_me; break;
    case WithApps: chosen = !process.app.isEmpty() && !process.app.startsWith(u"unit:"); break;
    case KernelThreads: chosen = has(client::KernelThread); break;
    case UsesSwap: chosen = process.swap > 0; break;
    case UsesDrives: chosen = process.readTotal > 0 || process.writeTotal > 0; break;
    case UsesNetwork: chosen = has(client::UsesNetwork); break;
    case UsesGraphics: chosen = has(client::UsesGpu); break;
    case UsesNpu: chosen = has(client::UsesNpu); break;
    case UsesMedia: chosen = has(client::UsesCamera) || m_mediaUsers.contains(process.key.pid); break;
    }
    if (!chosen)
        return false;
    return query.isEmpty() || process.name.contains(query, Qt::CaseInsensitive) || app.name.contains(query, Qt::CaseInsensitive)
           || QString::number(process.key.pid) == query || userName(process.user).compare(query, Qt::CaseInsensitive) == 0;
}

void ProcessModel::update(bool refreshAll)
{
    QHash<QString, ProcessRow> groups;
    QHash<QString, QList<ProcessRow>> children;
    QList<ProcessRow> flat;
    int count = 0, lockedCount = 0;
    client::Process sum;
    const QString query = m_search.trimmed();
    if (m_show == UsesMedia)
        findMediaUsers();
    if (!m_device.isEmpty())
        m_deviceIds = idsOfDevice();
    for (const client::Process &sampled : Session::instance().processes()) {
        if ((sampled.flags & client::KernelThread) == 0 && (sampled.flags & (client::IoDenied | client::DevicesDenied)) != 0)
            ++lockedCount;
        const std::optional<client::Process> used = onDevice(sampled);
        if (!used)
            continue;
        const client::Process &process = *used;
        const AppName &app = m_names.find(process.app, (process.flags & client::KernelThread) != 0);
        if (!matches(process, app, query))
            continue;
        ++count;
        add(sum, process);
        ProcessRow row{.group = false, .open = false, .depth = m_grouped ? 1 : 0, .members = 1, .locked = (process.flags & client::IoDenied) != 0 ? 1 : 0,
                       .closed = (process.flags & client::DevicesDenied) != 0 ? 1 : 0, .app = app.key, .name = process.name, .icon = app.icon, .totals = process};
        row.waiting = (process.flags & client::RatesWaiting) != 0 ? 1 : 0;
        row.paused = process.state == u"T";
        if (!m_grouped) {
            flat.append(std::move(row));
            continue;
        }
        ProcessRow &group = groups[app.key];
        const bool first = group.members++ == 0;
        if (first) {
            group.group = true;
            group.open = query.isEmpty() ? m_openGroups.contains(app.key) : !m_collapsedSearchGroups.contains(app.key);
            group.app = app.key;
            group.name = app.name;
            group.icon = app.icon;
            group.totals.user = process.user;
        }
        group.oneUser = group.oneUser && group.totals.user == process.user;
        group.locked += row.locked;
        group.closed += row.closed;
        group.waiting += row.waiting;
        group.paused = group.paused || row.paused;
        add(group.totals, process);
        // What only one process has is also its app's, as long as it is the only one.
        group.totals.state = first ? process.state : QString();
        group.totals.nice = first ? process.nice : 0;
        group.totals.key = first ? process.key : client::ProcessKey{};
        if (group.open)
            children[app.key].append(std::move(row));
    }

    // Threads of Linux have no memory of their own. What they and Linux use together belongs to the whole group.
    if (const auto kernel = groups.find(kKernelApp); kernel != groups.end())
        if (const client::Device *memory = Session::instance().device(u"memory"))
            if (const client::Reading *used = memory->find(u"memory.kernel"); used != nullptr && used->status == client::ReadingStatus::Ok)
                kernel->totals.memory = quint64(used->value.toDouble());

    QList<ProcessRow> wanted;
    int total = 0;
    if (m_grouped) {
        QList<ProcessRow> heads = groups.values();
        order(heads);
        total = int(heads.size());
        // The limit counts apps: an opened one still shows all its processes.
        if (m_limit > 0 && heads.size() > m_limit)
            heads.resize(m_limit);
        for (ProcessRow &head : heads) {
            QList<ProcessRow> &members = children[head.app];
            order(members);
            nestByParent(members);
            wanted.append(std::move(head));
            wanted.append(std::move(members));
        }
    } else {
        order(flat);
        total = int(flat.size());
        if (m_limit > 0 && flat.size() > m_limit)
            flat.resize(m_limit);
        wanted = std::move(flat);
    }
    sync(std::move(wanted), refreshAll);
    addTotals(sum);
    const bool counted = count != m_processCount || total != m_rowsTotal || lockedCount != m_lockedCount;
    m_processCount = count;
    m_rowsTotal = total;
    m_lockedCount = lockedCount;
    if (counted)
        Q_EMIT countChanged();
}

QString ProcessModel::graphicsDevice() const
{
    if (!m_device.isEmpty())
        return m_device.startsWith(u"gpu:") ? m_device : QString();
    QStringList cards;
    for (const client::Device &device : Session::instance().devices())
        if (device.kind == u"gpu")
            cards.append(device.id);
    return cards.size() == 1 ? cards.first() : QString();
}

void ProcessModel::addTotals(const client::Process &sum)
{
    const Settings &settings = *Session::instance().settings();
    QVariantMap totals;
    const auto total = [&](const QString &column, QStringView unit, double value) {
        totals.insert(column, QVariantMap{{u"text"_s, client::formatNumber(unit, value, settings.units())}, {u"number"_s, value},
                                          {u"help"_s, i18n("Of the programs in this table")}});
    };
    total(u"cpu"_s, u"percent", sum.cpu * (settings.cpuPerThread() ? m_cpuThreads : 1));
    total(u"readRate"_s, u"bytes/s", sum.read);
    total(u"writeRate"_s, u"bytes/s", sum.write);
    total(u"readTotal"_s, u"data-bytes", double(sum.readTotal));
    total(u"writeTotal"_s, u"data-bytes", double(sum.writeTotal));
    total(u"memoryRead"_s, u"bytes/s", sum.memoryRead);
    total(u"receive"_s, u"net-bytes/s", sum.receive);
    total(u"send"_s, u"net-bytes/s", sum.send);
    total(u"connections"_s, u"count", sum.connections);
    total(u"openFiles"_s, u"count", sum.openFiles);
    total(u"threads"_s, u"count", sum.threads);
    // Programs share memory, so their amounts cannot be added up. What the whole device uses is known instead.
    const auto insertWhole = [&](const QString &column, const QString &text, double value) {
        totals.insert(column, QVariantMap{{u"text"_s, i18nc("%1 is an amount: of the whole computer", "All %1", text)}, {u"number"_s, value},
                                          {u"help"_s, i18n("Of the whole computer: shared memory cannot be added up by program")}});
    };
    const auto all = [&](const QString &column, QStringView unit, double value) { insertWhole(column, client::formatNumber(unit, value, settings.units()), value); };
    const auto whole = [&](const QString &column, const QString &device, const QString &metric) {
        if (const QString text = Session::instance().text(device, metric); !text.isEmpty())
            insertWhole(column, text, Session::instance().number(device, metric));
    };
    whole(u"memory"_s, u"memory"_s, u"memory.used"_s);
    whole(u"swap"_s, u"swap"_s, u"swap.used"_s);
    if (const QString card = graphicsDevice(); !card.isEmpty()) {
        whole(u"gpu"_s, card, u"gpu.usage"_s);
        whole(u"gpuReserved"_s, card, u"gpu.vram.used"_s);
        whole(u"gpuShared"_s, card, u"gpu.shared.used"_s);
        // A program's graphics memory is in the part reserved for graphics and in the part shared with the rest.
        const double reserved = Session::instance().number(card, u"gpu.vram.used"_s), shared = Session::instance().number(card, u"gpu.shared.used"_s);
        if (!std::isnan(reserved) || !std::isnan(shared))
            all(u"gpuMemory"_s, u"bytes"_s, (std::isnan(reserved) ? 0 : reserved) + (std::isnan(shared) ? 0 : shared));
    }
    if (std::exchange(m_totals, totals) != totals)
        Q_EMIT totalsChanged();
}

void ProcessModel::order(QList<ProcessRow> &wanted) const
{
    // While the pointer is over the list, rows stay where they are, so that a click hits the row that was aimed at.
    QHash<std::pair<QString, client::ProcessKey>, int> place;
    if (m_holdOrder)
        for (int i = 0; i < rows().size(); ++i)
            place.insert(ProcessRowId{}(rows()[i]), i);
    std::ranges::sort(wanted, [&](const ProcessRow &a, const ProcessRow &b) {
        if (m_holdOrder) {
            const int x = place.value(ProcessRowId{}(a), INT_MAX), y = place.value(ProcessRowId{}(b), INT_MAX);
            if (x != y)
                return x < y;
        }
        if (const int result = compare(a, b, m_column); result != 0)
            return m_descending ? result > 0 : result < 0;
        // Equal values: always the same order, so that idle processes do not jump around.
        if (const int byName = a.name.compare(b.name, Qt::CaseInsensitive); byName != 0)
            return byName < 0;
        return a.totals.key.pid < b.totals.key.pid;
    });
}

QString ProcessModel::lockedText() { return i18nc("short: needs administrator access", "Locked"); }

QString ProcessModel::columnText(const ProcessRow &row, int role) const
{
    const client::UnitChoices &units = Session::instance().settings()->units();
    const client::Process &p = row.totals;
    const bool waiting = row.waiting == row.members;
    const bool kernel = (p.flags & client::KernelThread) != 0;
    const QString unknown = u"—"_s;
    const auto number = [&](QStringView unit, double value) { return client::formatNumber(unit, value, units); };
    // Drive use needs the file "io", connections and graphics need the open files: Linux hides both for other users.
    const auto drive = [&](QStringView unit, double value) {
        if (row.locked == row.members)
            return lockedText();
        return waiting && unit == u"bytes/s" ? unknown : number(unit, value);
    };
    const auto device = [&](client::ProcessFlag flag, QStringView unit, double value) {
        if ((p.flags & flag) == 0)
            return row.closed == row.members && !kernel ? lockedText() : unknown;
        return number(unit, value);
    };
    // A program that uses graphics memory of which the parts are not known: a dash, not 0.
    const auto part = [&](quint64 value) {
        return (p.flags & client::UsesGpu) != 0 && !p.gpuSplit ? unknown : device(client::UsesGpu, u"bytes", double(value));
    };
    switch (role) {
    case GpuReservedRole: return part(p.gpuReserved);
    case GpuSharedRole: return part(p.gpuShared);
    case CpuRole:
        return waiting ? unknown : number(u"percent", p.cpu * (Session::instance().settings()->cpuPerThread() ? m_cpuThreads : 1));
    case MemoryRole: return !row.group && kernel ? unknown : number(u"bytes", double(p.memory));
    case SwapRole: return kernel ? unknown : number(u"bytes", double(p.swap));
    case ReadRole: return drive(u"bytes/s", p.read);
    case WriteRole: return drive(u"bytes/s", p.write);
    case ReadTotalRole: return drive(u"data-bytes", double(p.readTotal));
    case WriteTotalRole: return drive(u"data-bytes", double(p.writeTotal));
    case GpuRole: return device(client::UsesGpu, u"percent", p.gpu);
    case GpuMemoryRole: return device(client::UsesGpu, u"bytes", double(p.gpuMemory));
    case ReceiveRole: return waiting ? unknown : device(client::UsesNetwork, u"net-bytes/s", p.receive);
    case SendRole: return waiting ? unknown : device(client::UsesNetwork, u"net-bytes/s", p.send);
    case ConnectionsRole: return device(client::UsesNetwork, u"count", double(p.connections));
    case MemoryReadRole:
        if ((p.flags & client::MemoryReads) != 0)
            return number(u"bytes/s", p.memoryRead);
        return (p.flags & client::MemoryReadsDenied) != 0 ? lockedText() : unknown;
    case OpenFilesRole: return row.closed == row.members ? lockedText() : number(u"count", double(p.openFiles));
    }
    return {};
}

QVariant ProcessModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const ProcessRow &row = rows()[index.row()];
    const client::Process &p = row.totals;
    switch (role) {
    case IsGroupRole: return row.group;
    case OpenRole: return row.open;
    case DepthRole: return row.depth;
    case MembersRole: return row.members;
    case AppRole: return row.app;
    case Qt::DisplayRole:
    case NameRole: return row.name;
    case IconRole: return row.icon;
    case PidRole: return p.key.pid;
    case StartRole: return QString::number(p.key.start);  // JavaScript numbers are not exact enough
    case UserRole: return row.oneUser ? userName(p.user) : i18nc("processes of more than one user", "Several");
    case CpuNumberRole: return p.cpu;
    case ThreadsRole: return p.threads;
    case PausedRole: return row.paused;
    case MineRole: return p.user == m_me;
    case FlagsRole: return p.flags;
    case NiceRole: return p.nice;
    // One process has these; an app of many has no single answer.
    case PriorityRole: return row.members > 1 ? u"—"_s : QString::number(p.nice);
    case StateRole: return row.members > 1 ? u"—"_s : stateWord(p.state);
    case MemoryShareRole: return 100.0 * double(p.memory) / m_physicalMemory;
    case CpuRole:
    case MemoryRole:
    case ReadRole:
    case WriteRole:
    case GpuRole:
    case SwapRole:
    case ReadTotalRole:
    case WriteTotalRole:
    case GpuMemoryRole:
    case GpuReservedRole:
    case GpuSharedRole:
    case ReceiveRole:
    case SendRole:
    case ConnectionsRole:
    case MemoryReadRole:
    case OpenFilesRole: return columnText(row, role);
    }
    return {};
}

QHash<int, QByteArray> ProcessModel::roleNames() const
{
    return {{IsGroupRole, "isGroup"}, {OpenRole, "open"}, {DepthRole, "depth"}, {MembersRole, "members"}, {AppRole, "app"}, {NameRole, "name"},
            {IconRole, "iconName"}, {PidRole, "pid"}, {StartRole, "start"}, {UserRole, "user"}, {CpuRole, "cpu"}, {CpuNumberRole, "cpuNumber"},
            {MemoryRole, "memory"}, {ReadRole, "readRate"}, {WriteRole, "writeRate"}, {GpuRole, "gpu"}, {ThreadsRole, "threads"},
            {PausedRole, "paused"}, {MineRole, "mine"}, {FlagsRole, "flags"}, {MemoryShareRole, "memoryShare"}, {SwapRole, "swap"},
            {ReadTotalRole, "readTotal"}, {WriteTotalRole, "writeTotal"}, {GpuMemoryRole, "gpuMemory"}, {ReceiveRole, "receive"},
            {SendRole, "send"}, {ConnectionsRole, "connections"}, {OpenFilesRole, "openFiles"}, {NiceRole, "nice"},
            {PriorityRole, "priority"}, {StateRole, "state"}, {MemoryReadRole, "memoryRead"}, {GpuReservedRole, "gpuReserved"},
            {GpuSharedRole, "gpuShared"}};
}

QVariantList ProcessModel::keysOf(int row) const
{
    QVariantList out;
    if (row < 0 || row >= rows().size())
        return out;
    const ProcessRow &wanted = rows()[row];
    const auto append = [&](const client::ProcessKey &key) {
        out.append(QVariantMap{{u"pid"_s, key.pid}, {u"start"_s, QString::number(key.start)}});
    };
    if (!wanted.group) {
        append(wanted.totals.key);
        return out;
    }
    // Only what the row shows: hidden by a filter means not chosen.
    const QString query = m_search.trimmed();
    for (const client::Process &process : Session::instance().processes()) {
        const AppName &app = m_names.find(process.app, (process.flags & client::KernelThread) != 0);
        if (app.key == wanted.app && !app.collection && onDevice(process) && matches(process, app, query))
            append(process.key);
    }
    return out;
}

}  // namespace argussweep::app
