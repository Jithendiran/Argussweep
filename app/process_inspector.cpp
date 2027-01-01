#include "process_inspector.h"

#include "process_actions.h"
#include "process_model.h"

#include <KLocalizedString>

using namespace Qt::StringLiterals;

namespace argussweep::app {
namespace {

constexpr int kRefreshMs = 2000;

enum Section { AtAGlance, Memory, Drives, Processor, Identity, Safety, kSections };

// The section of a reading. Order here is the order on screen; everything else follows by its id.
struct Placed {
    QStringView id;
    Section section;
};
constexpr Placed kPlaced[] = {
    {u"process.status.State", AtAGlance}, {u"process.start", AtAGlance}, {u"process.cpu_time", AtAGlance}, {u"process.memory.Pss", AtAGlance},
    {u"process.status.VmRSS", AtAGlance}, {u"process.gpu.memory", AtAGlance}, {u"process.gpu.reserved", AtAGlance},
    {u"process.gpu.shared", AtAGlance}, {u"process.status.Threads", AtAGlance}, {u"process.files_on_drives", AtAGlance},
    {u"process.open_files", AtAGlance}, {u"process.exe", AtAGlance},
    {u"process.command", AtAGlance}, {u"process.cwd", AtAGlance},
    {u"process.nice", Processor}, {u"process.status.Cpus_allowed_list", Processor}, {u"process.wchan", Processor},
    {u"process.faults.minor", Memory}, {u"process.faults.major", Memory}, {u"process.oom_score", Memory}, {u"process.status.Mems_allowed_list", Memory},
    {u"process.security_label", Safety}, {u"process.status.Seccomp", Safety}, {u"process.status.NoNewPrivs", Safety},
    {u"process.status.CapEff", Safety}, {u"process.status.CapBnd", Safety}, {u"process.status.TracerPid", Safety}, {u"process.status.Umask", Safety},
    {u"process.status.voluntary_ctxt_switches", Processor}, {u"process.status.nonvoluntary_ctxt_switches", Processor},
};

// The place of a reading in the fixed order; behind all others when it has none.
int placeOf(QStringView id)
{
    const auto found = std::ranges::find(kPlaced, id, &Placed::id);
    return int(found - std::begin(kPlaced));
}

// The group of the panel a reading belongs to.
Section sectionOf(QStringView id)
{
    if (const int place = placeOf(id); place < int(std::size(kPlaced)))
        return kPlaced[place].section;
    if (id.startsWith(u"process.memory.") || id.startsWith(u"process.status.Vm") || id.startsWith(u"process.status.Rss"))
        return Memory;
    return id.startsWith(u"process.io.") ? Drives : Identity;
}

// The heading of a group.
QString sectionTitle(Section section)
{
    switch (section) {
    case AtAGlance: return i18n("At a glance");
    case Memory: return i18n("Memory");
    case Drives: return i18n("Drives");
    case Processor: return i18n("Processor time");
    case Identity: return i18n("Identity");
    case Safety: return i18n("Rights and protection");
    case kSections: break;
    }
    return {};
}

// The order on the panel.
void arrange(QList<ReadingRow> &rows)
{
    std::ranges::stable_sort(rows, {}, [](const ReadingRow &row) { return std::pair(sectionOf(row.info.id), placeOf(row.info.id)); });
}

// The rows made from the table's list alone: the service's details do not have them.
constexpr QStringView kListedOnly[] = {u"process.gpu.memory", u"process.gpu.reserved", u"process.gpu.shared", u"process.files_on_drives"};

// Those rows for one process; a value that Linux hides is locked, not 0.
QList<ReadingRow> listedRows(const client::Process &process)
{
    QList<ReadingRow> out;
    const auto row = [&](const QString &id, const QString &label, const QString &unit, const QString &help, double value,
                         client::ReadingStatus status = client::ReadingStatus::Ok) {
        out.append({{id, status, value}, {id, label, unit, {}, {}, u"fd/"_s, help}});
    };
    if ((process.flags & client::UsesGpu) != 0) {
        row(u"process.gpu.memory"_s, i18n("Graphics memory"), u"bytes"_s, i18n("Reserved and shared graphics memory together."),
            double(process.gpuMemory));
        if (process.gpuSplit) {
            row(u"process.gpu.reserved"_s, i18n("Reserved for graphics"), u"bytes"_s, i18n("Memory set aside for graphics only."),
                double(process.gpuReserved));
            row(u"process.gpu.shared"_s, i18n("Shared from RAM"), u"bytes"_s, i18n("Ordinary RAM that graphics borrows."),
                double(process.gpuShared));
        }
    }
    if ((process.flags & client::KernelThread) == 0)
        row(u"process.files_on_drives"_s, i18n("Files on drives"), u"count"_s,
            i18n("Files it has open on your drives. Connections and devices are not counted."), double(process.openFiles),
            (process.flags & client::DevicesDenied) != 0 ? client::ReadingStatus::NeedsAdmin : client::ReadingStatus::Ok);
    return out;
}

}  // namespace

QVariant TextTableModel::data(const QModelIndex &index, int role) const
{
    return role == Qt::DisplayRole && checkIndex(index, CheckIndexOption::IndexIsValid) ? rows()[index.row()].cells : QVariant();
}

void TextTableModel::show(const QList<QStringList> &rows)
{
    QList<TextRow> wanted;
    wanted.reserve(rows.size());
    for (const QStringList &cells : rows)
        wanted.append({int(wanted.size()), cells});
    sync(std::move(wanted));
}

ProcessInspector::ProcessInspector(QObject *parent) : SyncedListModel(parent)
{
    m_timer.setInterval(kRefreshMs);
    connect(&m_timer, &QTimer::timeout, this, &ProcessInspector::refresh);
    connect(Session::instance().admin(), &client::AdminAccess::unlockedChanged, this, [this] {
        clearSecrets();
        refresh();
    });
    connect(&Session::instance(), &Session::processesChanged, this, [this] {
        if (rows().isEmpty())
            return;  // the first answer is not there yet
        QList<ReadingRow> now = rows();
        takeFromList(now);
        sync(std::move(now));
    });
}

void ProcessInspector::setProcess(const QVariantMap &process)
{
    m_process = process;
    m_key = keyFrom(process);
    m_ended = false;
    m_protected = false;
    clearSecrets();
    Q_EMIT processChanged();
    refresh();
}

void ProcessInspector::setActive(bool active)
{
    m_active = active;
    active ? m_timer.start() : m_timer.stop();
    if (!active)
        clearSecrets();
    Q_EMIT processChanged();
    refresh();
}

void ProcessInspector::setList(const QString &list)
{
    m_list = list;
    clearSecrets();
    refresh();
}

void ProcessInspector::clearSecrets()
{
    ++m_question;
    m_table = {};
    m_rows.show({});
    m_needsAdmin = false;
    m_waiting = true;
    sync({});
    Q_EMIT listChanged();
}

void ProcessInspector::refresh()
{
    Session &session = Session::instance();
    if (m_pending || !m_active || m_key.pid == 0 || m_ended || !session.windowVisible())
        return;
    // As the user when that is enough. Through the helper, once unlocked, for processes of others, and for one's own
    // that Linux keeps from their owner, such as this app itself after "Unlock".
    const bool mine = m_process.value(u"mine"_s).toBool();
    const bool helper = session.admin()->unlocked() && (!mine || m_protected);
    client::ProcessAccess &access = helper ? static_cast<client::ProcessAccess &>(*session.admin()) : session.source();
    m_pending = true;
    const auto current = [this, question = m_question] {
        m_pending = false;
        if (question != m_question) {
            refresh();
            return false;
        }
        return true;
    };
    const auto failed = [this, helper](client::SourceError error) {
        if (error == client::SourceError::NeedsAdmin && retryThroughHelper(helper))
            return;
        m_ended = m_ended || error == client::SourceError::Gone;
        m_needsAdmin = error == client::SourceError::NeedsAdmin;
        m_waiting = false;
        Q_EMIT processChanged();
        Q_EMIT listChanged();
    };
    if (m_list.isEmpty())
        access.details(this, m_key, [this, current, failed, helper](const auto &answer) {
            if (!current())
                return;
            if (!answer)
                return failed(answer.error());
            const auto locked = [](const client::Reading &reading) { return reading.status == client::ReadingStatus::NeedsAdmin; };
            if (std::ranges::any_of(*answer, locked) && retryThroughHelper(helper))
                return;
            showDetails(*answer);
        });
    else
        access.list(this, m_key, m_list, [this, current, failed](const auto &answer) {
            if (!current())
                return;
            if (!answer)
                return failed(answer.error());
            m_needsAdmin = false;
            m_waiting = false;
            m_table = *answer;
            if (m_list == u"limits")
                for (QStringList &row : m_table.rows)
                    for (QString &cell : row)
                        cell = client::formatLimit(cell, Session::instance().settings()->units());
            m_rows.show(m_table.rows);
            Q_EMIT listChanged();
        });
}

bool ProcessInspector::retryThroughHelper(bool askedHelper)
{
    if (askedHelper || !Session::instance().admin()->unlocked())
        return false;
    m_protected = true;
    refresh();
    return true;
}

void ProcessInspector::showDetails(const QList<client::Reading> &readings)
{
    QList<ReadingRow> wanted;
    bool locked = false;
    for (const client::Reading &reading : readings) {
        const auto info = Session::instance().catalogue().constFind(reading.id);
        // Lines that do not exist for this process (memory of a kernel worker) would only be noise.
        if (info == Session::instance().catalogue().cend() || reading.status == client::ReadingStatus::Unsupported)
            continue;
        locked = locked || reading.status == client::ReadingStatus::NeedsAdmin;
        wanted.append({reading, *info});
    }
    arrange(wanted);
    takeFromList(wanted);
    sync(std::move(wanted));
    m_needsAdmin = locked;
    m_waiting = false;
    Q_EMIT listChanged();
}

void ProcessInspector::takeFromList(QList<ReadingRow> &readings) const
{
    const QList<client::Process> &all = Session::instance().processes();
    const auto listed = std::ranges::find(all, m_key, &client::Process::key);
    if (listed == all.cend())
        return;  // it has ended: what was read last stays
    const bool driveShown = (listed->flags & client::IoDenied) == 0;
    for (ReadingRow &row : readings) {
        if (row.reading.status != client::ReadingStatus::Ok)
            continue;  // locked stays locked
        const QString &id = row.info.id;
        QVariant &value = row.reading.value;
        if (id == u"process.status.State")
            value = stateWord(listed->state);
        else if (id == u"process.status.Threads")
            value = double(listed->threads);
        else if (id == u"process.status.VmRSS")
            value = double(listed->memory);
        else if (id == u"process.status.VmSwap")
            value = double(listed->swap);
        else if (id == u"process.nice")
            value = double(listed->nice);
        else if (id == u"process.io.read_bytes" && driveShown)
            value = double(listed->readTotal);
        else if (id == u"process.io.write_bytes" && driveShown)
            value = double(listed->writeTotal);
    }
    readings.removeIf([](const ReadingRow &row) { return std::ranges::contains(kListedOnly, QStringView(row.info.id)); });
    readings += listedRows(*listed);
    arrange(readings);
}

QVariant ProcessInspector::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const ReadingRow &row = rows()[index.row()];
    switch (role) {
    case MetricRole: return row.info.id;
    case SectionRole: return sectionTitle(sectionOf(row.info.id));
    case Qt::DisplayRole:
    case LabelRole: return row.info.label;
    case ValueRole: return client::formatReading(row.reading, row.info, Session::instance().settings()->units());
    case StatusRole: return int(row.reading.status);
    case PrivateRole: return row.info.access == u"private" && row.reading.status == client::ReadingStatus::Ok;
    case HelpRole: return row.info.help;
    case SourceRole: return row.info.source;
    }
    return {};
}

QHash<int, QByteArray> ProcessInspector::roleNames() const
{
    return {{MetricRole, "metric"}, {SectionRole, "section"}, {LabelRole, "label"}, {ValueRole, "value"}, {StatusRole, "status"},
            {PrivateRole, "isPrivate"}, {HelpRole, "help"}, {SourceRole, "source"}};
}

}  // namespace argussweep::app
