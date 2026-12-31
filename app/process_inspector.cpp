#include "process_inspector.h"

#include "process_actions.h"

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
    {u"process.status.VmRSS", AtAGlance}, {u"process.status.Threads", AtAGlance}, {u"process.open_files", AtAGlance}, {u"process.exe", AtAGlance},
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
    std::ranges::stable_sort(wanted, {}, [](const ReadingRow &row) { return std::pair(sectionOf(row.info.id), placeOf(row.info.id)); });
    sync(std::move(wanted));
    m_needsAdmin = locked;
    m_waiting = false;
    Q_EMIT listChanged();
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
