#include "cli/live.h"

#include <QTimer>
#include <algorithm>
#include <cmath>
#include <limits>

using namespace Qt::StringLiterals;
using namespace argussweep::client;

namespace argussweep::cli {
namespace {

constexpr int kFirstIntervalMs = 500, kIntervalMs = 2000;  // shares and speeds need two readings: the first two come fast
constexpr std::size_t kHistory = 300;                      // samples kept for a graph
constexpr int kMessageSamples = 3;
const QStringList kAlwaysRead{u"processes"_s, u"cpu"_s, u"memory"_s, u"gpu"_s, u"npu"_s, u"storage"_s, u"network"_s, u"power"_s};
// Asked once at the start, to know which pages there are.
const QStringList kLookFor{u"usb"_s, u"media"_s, u"bluetooth"_s, u"connected"_s, u"sensors"_s, u"kernel"_s, u"system"_s, u"health"_s};
const QStringList kGraphed{u"cpu.usage"_s,     u"memory.usage"_s,   u"swap.usage"_s,      u"gpu.usage"_s,        u"gpu.usage.video"_s,
                           u"npu.usage"_s,     u"disk.busy"_s,      u"disk.read.rate"_s,  u"disk.write.rate"_s,  u"net.receive.rate"_s,
                           u"net.send.rate"_s, u"battery.charge"_s, u"kernel.usage"_s,    u"kernel.memory.share"_s};
struct Level {
    QChar key;
    int nice;
    QStringView name;
};
constexpr Level kLevels[] = {{u'1', -5, u"High (needs administrator)"}, {u'2', 0, u"Normal"}, {u'3', 10, u"Low"}, {u'4', 19, u"Only when idle"}};

// Adds one sample and lets the oldest go.
void push(std::deque<double> &history, double value)
{
    history.push_back(value);
    while (history.size() > kHistory)
        history.pop_front();
}

}  // namespace

QString rowId(const Row &row) { return row.group ? u"a:"_s + row.app : u"p:%1:%2"_s.arg(row.key.pid).arg(row.key.start); }

LiveView::LiveView(MonitorSource &source, AdminAccess *admin, QObject *parent) : QObject(parent), m_source(source), m_admin(admin)
{
    connect(&m_source, &MonitorSource::devicesChanged, this, &LiveView::takeDevices);
    connect(&m_source, &MonitorSource::processesChanged, this, &LiveView::takeProcesses);
    connect(&m_source, &MonitorSource::stateChanged, this, &LiveView::changed);
    connect(&m_source, &MonitorSource::catalogueChanged, this, &LiveView::changed);
    if (m_admin == nullptr)
        return;
    connect(m_admin, &AdminAccess::unlockedChanged, this, [this] {
        if (!m_admin->unlocked())
            m_adminProcesses.clear();
        Q_EMIT changed();
    });
    connect(m_admin, &AdminAccess::secondsLeftChanged, this, &LiveView::changed);
    connect(m_admin, &AdminAccess::refused, this, &LiveView::say);
    connect(m_admin, &AdminAccess::helperMissing, this, [this] { say(u"Unlock needs the installed package: its helper is missing."_s); });
}

void LiveView::start() { applyTopics(); }

void LiveView::applyTopics()
{
    // The open page is read from the start, also while it is still being looked up which pages there are.
    QStringList wanted = kAlwaysRead + page().topics + (m_looked ? QStringList() : kLookFor);
    if (wantsMemoryReads())  // measured only while someone looks at it
        wanted.append(u"memory-reads"_s);
    wanted.sort();
    wanted.removeDuplicates();
    m_source.want(wanted, m_samples < 2 ? kFirstIntervalMs : kIntervalMs);
}

bool LiveView::wantsMemoryReads() const { return m_page == u"apps" && m_layout.columns.contains(u"memoryRead"_s); }

void LiveView::setTableLayout(const TableLayout &layout)
{
    m_layout = sensible(layout);
    Q_EMIT changed();
}

void LiveView::takeDevices()
{
    mergeDevices();
    for (const Device &device : std::as_const(m_devices)) {
        m_kinds.insert(device.kind);
        for (const Reading &reading : device.readings)
            if (kGraphed.contains(reading.id))
                push(m_history[device.id + u'/' + reading.id], number(&device, reading.id));
    }
    Q_EMIT changed();
}

void LiveView::takeProcesses()
{
    ++m_samples;
    if (m_messageAge > 0 && --m_messageAge == 0)
        m_message.clear();
    // Histories of apps and of processes; what has ended is forgotten.
    QHash<QString, History> kept;
    const RowChoice all{.grouped = false};
    const RowChoice grouped{};
    for (const RowChoice &choice : {all, grouped})
        for (const Row &row : buildRows(processes(), m_groups, choice, 0)) {
            const QString id = rowId(row);
            const bool known = row.waiting < row.members;
            History cpu = m_rowHistory.take(id + u"/cpu"_s), memory = m_rowHistory.take(id + u"/memory"_s);
            push(cpu, known ? row.cpu : std::numeric_limits<double>::quiet_NaN());
            push(memory, double(row.memory));
            kept.insert(id + u"/cpu"_s, std::move(cpu));
            kept.insert(id + u"/memory"_s, std::move(memory));
        }
    m_rowHistory = std::move(kept);

    if (m_admin != nullptr && !m_askingPower) {
        m_askingPower = true;
        m_admin->hardware(this, [this](const auto &answer) {
            m_askingPower = false;
            m_power = answer.value_or(QList<Device>());
            mergeDevices();
            Q_EMIT changed();
        });
    }
    if (m_admin != nullptr && m_admin->unlocked() && !m_askingAdmin) {
        m_askingAdmin = true;
        m_admin->processes(this, wantsMemoryReads(), [this](const auto &answer) {
            m_askingAdmin = false;
            // The first list has no speeds yet: until the second one, the user's own list is better.
            const bool ready = answer && std::ranges::any_of(*answer, [](const Process &p) { return (p.flags & RatesWaiting) == 0; });
            m_adminProcesses = ready ? *answer : QList<Process>();
            Q_EMIT changed();
        });
    }
    askDetails();
    askList();
    // Not from inside the source's own answer: a new wish changes what it is waiting for.
    if (m_samples == 2 || (!m_looked && m_samples > 2 && m_source.settled()))
        QTimer::singleShot(0, this, [this] {
            m_looked = m_looked || (m_samples > 2 && m_source.settled());
            applyTopics();
        });
    Q_EMIT changed();
}

void LiveView::mergeDevices()
{
    m_devices = m_source.devices();
    for (Device &device : m_devices) {
        if (device.kind != u"cpu")
            continue;
        for (Reading &reading : device.readings)
            if (reading.id == u"cpu.power" && reading.status == ReadingStatus::NeedsAdmin)
                for (const Device &power : std::as_const(m_power))
                    if (const Reading *better = power.find(reading.id)) {
                        reading = *better;
                        break;
                    }
    }
}

void LiveView::askDetails()
{
    if (m_page != u"apps" || m_askingDetails)
        return;
    const QList<Row> all = rows();
    const int index = chosenIndex(all);
    if (index < 0 || all[index].group)
        return;
    const ProcessKey key = all[index].key;
    const auto take = [this, key](const auto &answer) {
        m_askingDetails = false;
        m_detailsOf = key;
        m_details = answer.value_or(QList<Reading>());
        Q_EMIT changed();
    };
    m_askingDetails = true;
    if (m_admin != nullptr && m_admin->unlocked())
        m_admin->details(this, key, take);
    else
        m_source.details(this, key, take);
}

void LiveView::askList()
{
    if (m_mode != Mode::List || m_askingList)
        return;
    const auto take = [this, key = m_listing.process, list = m_listing.list](const auto &answer) {
        m_askingList = false;
        if (m_mode != Mode::List || m_listing.process != key || m_listing.list != list)
            return askList();  // another list was opened meanwhile
        if (answer) {
            m_listing.table = *answer;
            if (list == u"limits")
                for (QStringList &row : m_listing.table.rows)
                    for (QString &cell : row)
                        cell = formatLimit(cell, m_units);
        }
        else if (answer.error() == SourceError::NeedsAdmin)
            m_listing.table = {{u"Only the administrator may see this. Press Esc, then U to unlock."_s}, {}, false};
        else
            m_listing.table = {{u"This list could not be read."_s}, {}, false};
        m_listing.read = true;
        Q_EMIT changed();
    };
    m_askingList = true;
    if (m_admin != nullptr && m_admin->unlocked())
        m_admin->list(this, m_listing.process, m_listing.list, take);
    else
        m_source.list(this, m_listing.process, m_listing.list, take);
}

const QList<Process> &LiveView::processes() const
{
    return m_admin != nullptr && m_admin->unlocked() && !m_adminProcesses.isEmpty() ? m_adminProcesses : m_source.processes();
}

QList<const Device *> LiveView::devicesOf(const QStringList &kinds) const
{
    QList<const Device *> out;
    for (const QString &kind : kinds)
        for (const Device &device : m_devices)
            if (device.kind == kind)
                out.append(&device);
    return out;
}

const Device *LiveView::firstOf(const QString &kind) const
{
    const auto found = std::ranges::find(m_devices, kind, &Device::kind);
    return found == m_devices.cend() ? nullptr : &*found;
}

double LiveView::number(const Device *device, QStringView metric)
{
    const Reading *const reading = device == nullptr ? nullptr : device->find(metric);
    if (reading == nullptr || reading->status != ReadingStatus::Ok || reading->value.typeId() != QMetaType::Double)
        return std::numeric_limits<double>::quiet_NaN();
    return reading->value.toDouble();
}

QString LiveView::text(const Device *device, const QString &metric) const
{
    const Reading *const reading = device == nullptr ? nullptr : device->find(metric);
    if (reading == nullptr)
        return {};
    const MetricInfo info = m_source.catalogue().value(metric);
    if (info.access == u"private" && reading->status == ReadingStatus::Ok)
        return u"(hidden)"_s;
    return formatReading(*reading, info, m_units);
}

QString LiveView::label(const QString &metric) const
{
    const QString label = m_source.catalogue().value(metric).label;
    return label.isEmpty() ? metric : label;
}

const LiveView::History &LiveView::history(const Device *device, const QString &metric) const
{
    static const History none;
    if (device == nullptr)
        return none;
    const auto found = m_history.constFind(device->id + u'/' + metric);
    return found == m_history.cend() ? none : found.value();
}

QList<Row> LiveView::rows()
{
    const double kernel = number(firstOf(u"memory"_s), u"memory.kernel");
    return buildRows(processes(), m_groups, m_choice, std::isfinite(kernel) ? quint64(kernel) : 0);
}

// ---- keys

QList<const PageDef *> LiveView::shownPages() const
{
    QList<const PageDef *> out;
    for (const PageDef &page : pageDefs())
        if (page.always || page.id == m_page || std::ranges::any_of(page.kinds, [this](const QString &kind) { return m_kinds.contains(kind); }))
            out.append(&page);
    return out;
}

const PageDef &LiveView::page() const
{
    return *std::ranges::find(pageDefs(), m_page, &PageDef::id);
}

void LiveView::open(const QString &id)
{
    m_page = id;
    m_scroll = 0;
    m_listTop = 0;
    m_mode = Mode::Browse;
    applyTopics();
    askDetails();
}

void LiveView::press(const KeyPress &press)
{
    const QChar c = press.key == Key::Text ? press.text : QChar();
    switch (m_mode) {
    case Mode::Help:
        m_mode = Mode::Browse;
        break;
    case Mode::Confirm:
        m_mode = Mode::Browse;
        if (c == u'y' || c == u'Y')  // nothing else does it: not Enter, which is pressed without reading
            m_yes({});
        break;
    case Mode::Priority:
        m_mode = Mode::Browse;
        for (const Level &level : kLevels)
            if (c == level.key)
                m_yes(QString::number(level.nice));
        break;
    case Mode::Filter: {
        QString &filter = m_page == u"services" ? m_serviceFilter : m_choice.filter;
        if (press.key == Key::Text && press.text.isPrint())
            filter += press.text;
        else if (press.key == Key::Backspace)
            filter.chop(1);
        else if (press.key == Key::Escape)
            filter.clear(), m_mode = Mode::Browse;
        else if (press.key == Key::Enter)
            m_mode = Mode::Browse;
        else
            browseKey(press);  // the arrows go on working
        m_service = 0;
        break;
    }
    case Mode::List:
        if (press.key == Key::Escape || c == u'q')
            m_mode = Mode::Browse;
        else if (press.key == Key::Up)
            --m_listing.scroll;
        else if (press.key == Key::Down)
            ++m_listing.scroll;
        else if (press.key == Key::PageUp)
            m_listing.scroll -= m_height;
        else if (press.key == Key::PageDown || c == u' ')
            m_listing.scroll += m_height;
        break;
    case Mode::Browse:
        browseKey(press);
        break;
    case Mode::Columns:
        columnsKey(press);
        break;
    }
    Q_EMIT changed();
}

void LiveView::browseKey(const KeyPress &press)
{
    const QChar c = press.key == Key::Text ? press.text : QChar();
    const bool list = m_page == u"apps" || m_page == u"services";
    const auto turnPage = [this](int steps) {
        const QList<const PageDef *> pages = shownPages();
        const auto at = std::ranges::find(pages, m_page, &PageDef::id) - pages.begin();
        open(pages[(at + steps + pages.size()) % pages.size()]->id);
    };
    if (c == u'q')
        Q_EMIT quit();
    else if (c == u'?')
        m_mode = Mode::Help;
    else if (press.key == Key::Tab)
        turnPage(1);
    else if (press.key == Key::BackTab)
        turnPage(-1);
    else if (const qsizetype number = c.isNull() ? -1 : kPageKeys.indexOf(c); number >= 0) {
        if (const QList<const PageDef *> pages = shownPages(); number < pages.size())
            open(pages[number]->id);
    }
    else if ((c == u'U' || c == u'u') && m_admin != nullptr)
        m_admin->unlocked() ? m_admin->lock() : m_admin->unlock();
    else if (c == u'/' && list)
        m_mode = Mode::Filter;
    else if (press.key == Key::Escape)
        m_chosen = false, m_scroll = 0, m_service = 0, m_choice.filter.clear(), m_serviceFilter.clear();
    else if (press.key == Key::Up)
        list ? move(-1) : turnPage(-1);
    else if (press.key == Key::Down)
        list ? move(1) : turnPage(1);
    else if (press.key == Key::PageUp)
        list ? move(-m_height) : void(m_scroll -= m_height - 2);
    else if (press.key == Key::PageDown || c == u' ')
        list ? move(m_height) : void(m_scroll += m_height - 2);
    else if (press.key == Key::Home)
        list ? move(-1'000'000) : void(m_scroll = 0);
    else if (press.key == Key::End)
        list ? move(1'000'000) : void(m_scroll = 1'000'000);
    else if (c == u'a' && page().programs)
        m_choice.sort = *page().programs, m_chosen = false, open(u"apps"_s);
    else if (m_page == u"apps")
        appsKey(press);
    else if (press.key == Key::Enter)
        open(u"apps"_s);
}

void LiveView::appsKey(const KeyPress &press)
{
    const QChar c = press.key == Key::Text ? press.text : QChar();
    if (c == u's') {  // the next of the columns on the table, then the name
        const QStringList keys = shownColumns();
        qsizetype next = 0;
        if (m_choice.sort != Sort::Name)
            next = keys.indexOf(columnDef(m_choice.sort).key) + 1;
        m_choice.sort = Sort::Name;
        if (next < keys.size())
            m_choice.sort = std::ranges::find(columnDefs(), keys[next], &ColumnDef::key)->id;
        m_followSort = true;
        return;
    }
    if (c == u'c') {
        m_mode = Mode::Columns;
        return;
    }
    if (press.key == Key::Left || press.key == Key::Right) {  // a table wider than the screen moves sideways
        if (m_scrolls)
            m_columnAt = std::max(0, m_columnAt + (press.key == Key::Right ? 1 : -1));  // the drawing keeps it inside
        return;
    }
    if (c == u'g') {
        m_choice.grouped = !m_choice.grouped;
        m_chosen = false;
        return;
    }
    const QList<Row> all = rows();
    const int index = chosenIndex(all);
    if (index < 0)
        return;
    const Row &row = all[index];
    if (press.key == Key::Enter) {  // opens an app; on an open one, or one of its processes, closes it
        if (!m_choice.grouped)
            return;
        choose(all, index);
        if (!row.group || row.open)
            m_choice.open.remove(row.app), m_chosenKey = {};  // back to the app's own row
        else
            m_choice.open.insert(row.app);
    } else if (c == u'p') {
        ask(row.stopped ? u"resume"_s : u"pause"_s);
    } else if (c == u'k') {
        ask(u"quit"_s);
    } else if (c == u'K') {
        ask(u"force-quit"_s);
    } else if (c == u'r') {
        ask(u"set-priority"_s);
    } else if (!row.group && (c == u't' || c == u'f' || c == u'n')) {
        choose(all, index);
        m_listing = {row.key, row.name, c == u't' ? u"threads"_s : c == u'f' ? u"files"_s : u"connections"_s, {}, false, 0};
        m_mode = Mode::List;
        askList();
    }
}

int LiveView::chosenIndex(const QList<Row> &all) const
{
    if (all.isEmpty())
        return -1;
    if (!m_chosen)
        return 0;
    for (qsizetype i = 0; i < all.size(); ++i)
        if (all[i].app == m_chosenApp && all[i].key == m_chosenKey)
            return int(i);
    return std::clamp(m_chosenAt, 0, int(all.size()) - 1);  // it has ended: what took its place
}

void LiveView::choose(const QList<Row> &all, int index)
{
    m_chosen = true;
    m_chosenApp = all[index].app;
    m_chosenKey = all[index].key;
    m_chosenAt = index;
}

void LiveView::move(int steps)
{
    if (m_page == u"services") {
        m_service = std::max(0, m_service + steps);  // the drawing keeps it inside the list
        return;
    }
    const QList<Row> all = rows();
    if (const int index = chosenIndex(all); index >= 0)
        choose(all, std::clamp(index + steps, 0, int(all.size()) - 1));
    askDetails();
}

QStringList LiveView::shownColumns() const
{
    if (m_layout.columns.isEmpty())
        return m_fitted;
    return m_layout.columns.mid(1);  // the first says "name"
}

void LiveView::columnsKey(const KeyPress &press)
{
    const QChar c = press.key == Key::Text ? press.text : QChar();
    const int count = int(columnDefs().size()) + 1, down = (count + 1) / 2;  // the name and every column, in two halves
    if (press.key == Key::Escape || press.key == Key::Enter || c == u'q' || c == u'c') {
        m_mode = Mode::Browse;
        return;
    }
    if (press.key == Key::Up || press.key == Key::Down || press.key == Key::Left || press.key == Key::Right) {
        const int step = press.key == Key::Up ? -1 : press.key == Key::Down ? 1 : press.key == Key::Left ? -down : down;
        m_pick = std::clamp(m_pick + step, 0, count - 1);
        return;
    }
    const QString key = m_pick == 0 ? u"name"_s : columnDefs()[m_pick - 1].key;
    TableLayout layout = m_layout;
    if (c == u' ' && m_pick > 0) {
        QStringList chosen = shownColumns();
        if (!chosen.removeOne(key))
            chosen.append(key);
        layout.columns = QStringList{u"name"_s} + chosen;
    } else if (c == u'-' || c == u'+' || c == u'=') {  // "=" is "+" without Shift
        const int width = layout.widths.value(key, m_pick == 0 ? m_nameWidth : m_drawnWidths.value(key, columnDefs()[m_pick - 1].width));
        layout.widths.insert(key, width + (c == u'-' ? -1 : 1));
    } else if (c == u'd') {
        layout = {};
    } else {
        return;
    }
    layout = sensible(layout);
    if (layout.columns == m_layout.columns && layout.widths == m_layout.widths)
        return;  // at a limit
    m_layout = layout;
    m_columnAt = 0;
    applyTopics();
    Q_EMIT layoutChanged();
}

void LiveView::ask(const QString &action)
{
    const QList<Row> all = rows();
    const int index = chosenIndex(all);
    if (index < 0)
        return;
    const Row &row = all[index];
    choose(all, index);  // from now on the choice stays with this row
    if (row.group && row.collection)
        return say(u"%1 cannot be changed all at once: open it and choose one process."_s.arg(row.name));
    if (row.group && row.members > 1 && action == u"set-priority")
        return say(u"Priority is set for one process: open the app and choose one."_s);
    // Kept now, not when the answer comes: the rows move in between.
    const QString name = row.members > 1 ? u"%1 (%2 processes)"_s.arg(row.name).arg(row.members) : row.name;
    const QList<ProcessKey> keys = action == u"quit" ? row.roots : row.keys;
    if (action == u"set-priority") {
        m_question = name;
        m_yes = [this, name, keys, action](const QString &nice) { act(name, keys, action, nice); };
        m_mode = Mode::Priority;
    } else if (action == u"quit" || action == u"force-quit") {
        m_question = action == u"quit" ? u"Quit %1?"_s.arg(name) : u"Force quit %1? Unsaved work is lost."_s.arg(name);
        m_yes = [this, name, keys, action](const QString &) { act(name, keys, action, {}); };
        m_mode = Mode::Confirm;
    } else {
        act(name, keys, action, {});
    }
}

void LiveView::act(const QString &name, const QList<ProcessKey> &keys, const QString &action, const QString &argument)
{
    step({name, action, argument, keys, 0, std::nullopt}, false);
}

void LiveView::step(Job job, bool asAdmin)
{
    if (job.keys.isEmpty()) {
        if (job.done > 0)
            say(job.action == u"quit"         ? u"Asked %1 to quit"_s.arg(job.name)
                : job.action == u"force-quit" ? u"Ended %1"_s.arg(job.name)
                : job.action == u"pause"      ? u"Paused %1"_s.arg(job.name)
                : job.action == u"resume"     ? u"%1 continues"_s.arg(job.name)
                                              : u"Changed %1"_s.arg(job.name));
        else if (!job.worst)
            say(u"%1 had already ended"_s.arg(job.name));
        else if (*job.worst == SourceError::Refused)
            say(u"%1 is part of Linux and cannot be changed"_s.arg(job.name));
        else if (*job.worst == SourceError::NeedsAdmin || *job.worst == SourceError::Cancelled)
            say(u"%1 was not changed: administrator access was not given"_s.arg(job.name));
        else
            say(u"%1 could not be changed"_s.arg(job.name));
        return;
    }
    const ProcessKey key = job.keys.first();
    ProcessAccess &access = asAdmin && m_admin != nullptr ? static_cast<ProcessAccess &>(*m_admin) : m_source;
    access.control(this, key, job.action, job.argument, [this, job, asAdmin](const auto &answer) mutable {
        if (!answer && answer.error() == SourceError::NeedsAdmin && !asAdmin && m_admin != nullptr)
            return step(job, true);  // the same process again, with the password window
        job.keys.removeFirst();
        if (answer)
            ++job.done;
        else if (answer.error() != SourceError::Gone)
            job.worst = answer.error();
        // The person said no: do not ask again for every other process.
        if (asAdmin && !answer && (answer.error() == SourceError::Cancelled || answer.error() == SourceError::NeedsAdmin))
            job.keys.clear();
        step(job, false);
    });
}

void LiveView::say(const QString &message)
{
    m_message = message;
    m_messageAge = kMessageSamples;
    Q_EMIT changed();
}

}  // namespace argussweep::cli
