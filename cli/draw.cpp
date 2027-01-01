// What the live view looks like. Only drawing here: what keys do and what is read is in live.cpp.
#include "cli/live.h"

#include <QSysInfo>
#include <algorithm>
#include <cmath>
#include <limits>

using namespace Qt::StringLiterals;
using namespace argussweep::client;

namespace argussweep::cli {
namespace {

constexpr int kMinWidth = 60, kMinHeight = 12;
constexpr int kSidebar = 17, kSidebarFrom = 80;  // narrower screens have no sidebar
constexpr int kPanel = 28, kPanelFrom = 90;      // narrower pages have no details at the side
constexpr int kTopApps = 4, kPageApps = 8;
constexpr int kLeastName = 19;  // the name in a table of apps is not made narrower by the program
constexpr int kMore = 4;        // room for "▶ 3": columns that are to the right

// "19%", "8.7 MiB" ... empty for a value that is not known.
QString shown(QStringView unit, double value, const UnitChoices &units) { return std::isfinite(value) ? formatNumber(unit, value, units) : QString(); }

// The parts that are known, with dots between them.
QString joined(const QStringList &parts)
{
    QStringList known;
    for (const QString &part : parts)
        if (!part.isEmpty())
            known.append(part);
    return known.join(u" · "_s);
}

// A short speed for a narrow column: "35K", "1.2M", in the unit and the size the person chose.
QString compact(double bytes, const DataFormat &format)
{
    double value = format.unit == DataUnit::Bits ? bytes * 8 : bytes;
    const double step = format.unit == DataUnit::Binary ? 1024 : 1000;
    if (value <= 0)
        return u"0"_s;
    const std::array<QString, 5> marks{QString(), format.unit == DataUnit::Binary ? u"K"_s : u"k"_s, u"M"_s, u"G"_s, u"T"_s};
    std::size_t size = 0;
    const bool automatic = format.size == Magnitude::Automatic;
    while (size + 1 < marks.size() && (automatic ? value >= 999.5 : size < static_cast<std::size_t>(format.size))) {
        value /= step;
        ++size;
    }
    if (!automatic && value < 0.005)  // there is something, so it is not shown as nothing
        return u"<0.01"_s + marks[size];
    const int digits = automatic ? (size > 0 && value < 9.95 ? 1 : 0) : value >= 99.95 ? 0 : value >= 9.995 ? 1 : 2;
    return QString::number(value, 'f', digits) + marks[size];
}

// The unit behind the title of a column of speeds, as the person chose it.
QString speedMark(const ColumnDef &column, const UnitChoices &units)
{
    if (column.unit.isEmpty())
        return {};
    const bool network = column.id == Sort::Network || column.id == Sort::Download || column.id == Sort::Upload;
    return (network ? units.networkSpeed : units.driveSpeed).unit == DataUnit::Bits ? u" b/s"_s : u"/s"_s;
}

// The largest known value; 0 when there is none.
double largest(const std::deque<double> &values)
{
    double found = 0;
    for (const double value : values)
        if (std::isfinite(value))
            found = std::max(found, value);
    return found;
}

// Key and what it does, for the last line.
using Hint = std::pair<QString, QString>;
Line hintLine(const QList<Hint> &hints)  // the keys in bold, what they do dimmed
{
    Line line;
    for (const Hint &hint : hints)
        line.add(u"  "_s).add(hint.first, Style::Bold).add(u' ' + hint.second, Style::Dim);
    return line;
}

// "Sleeping" for the letter Linux reports.
QString stateWord(const QString &letter)
{
    if (letter == u"R") return u"Running"_s;
    if (letter == u"S") return u"Sleeping"_s;
    if (letter == u"D") return u"Waiting"_s;
    if (letter == u"T") return u"Paused"_s;
    if (letter == u"Z") return u"Ended"_s;
    if (letter == u"I") return u"Idle"_s;
    return letter;
}

// A text on as many lines of `width` columns as its words need.
QStringList wrapped(const QString &text, int width)
{
    QStringList out;
    QString line;
    for (const QString &word : text.split(u' ', Qt::SkipEmptyParts)) {
        if (!line.isEmpty() && columns(line) + 1 + columns(word) > width)
            out.append(std::exchange(line, QString()));
        line += (line.isEmpty() ? QString() : u" "_s) + word;
    }
    if (!line.isEmpty())
        out.append(cut(line, width));
    return out;
}

// Names with their values, in one column or two.
Lines factRows(const QList<std::pair<QString, QString>> &facts, int width)
{
    const int across = width >= 76 ? 2 : 1;
    const int cell = (width - 2 * (across - 1)) / across;
    const int down = (int(facts.size()) + across - 1) / across;
    Lines out;
    for (int row = 0; row < down; ++row) {
        Line line;
        for (int column = 0; column < across; ++column) {
            const int i = row + column * down;
            if (i >= facts.size())
                break;
            if (column > 0)
                line.add(u"  "_s);
            const int name = std::min(26, cell / 2);
            line.left(facts[i].first, name, Style::Dim).add(u" "_s).left(facts[i].second, cell - name - 1);
        }
        out.append(line);
    }
    return out;
}

// What one column says about a row of the table of apps.
QString cellText(const Row &row, Sort column, const UnitChoices &units)
{
    const bool waiting = row.waiting == row.members;
    const bool noDrive = row.driveLocked == row.members, noNetwork = row.networkLocked == row.members;
    const bool kernel = row.app == kKernelApp;
    // Linux hides the open devices of other users' processes, and with them their use of the graphics processor.
    const bool noGraphics = noNetwork && !row.usesGpu && !kernel;
    const auto speed = [&](bool locked, double value, const DataFormat &format) {
        return locked ? u"locked"_s : waiting ? u"-"_s : compact(value, format);
    };
    const auto amount = [&](quint64 value) { return formatNumber(u"bytes", double(value), units); };
    const auto total = [&](quint64 value) { return noDrive ? u"locked"_s : formatNumber(u"data-bytes", double(value), units); };
    switch (column) {
    case Sort::Cpu: return waiting ? u"-"_s : formatNumber(u"percent", row.cpu);
    case Sort::Memory: return !row.group && kernel && row.memory == 0 ? u"—"_s : amount(row.memory);
    case Sort::Gpu: return noGraphics ? u"locked"_s : waiting ? u"-"_s : formatNumber(u"percent", row.gpu);
    case Sort::Drive: return speed(noDrive, row.drive, units.driveSpeed);
    case Sort::Network: return speed(noNetwork, row.network, units.networkSpeed);
    case Sort::Read: return speed(noDrive, row.read, units.driveSpeed);
    case Sort::Write: return speed(noDrive, row.write, units.driveSpeed);
    case Sort::Download: return speed(noNetwork, row.receive, units.networkSpeed);
    case Sort::Upload: return speed(noNetwork, row.send, units.networkSpeed);
    case Sort::MemoryRead: return row.readsKnown > 0 ? speed(false, row.memoryRead, units.driveSpeed) : row.readsLocked == row.members ? u"locked"_s : u"—"_s;
    case Sort::Swap: return kernel ? u"—"_s : amount(row.swap);
    case Sort::ReadTotal: return total(row.readTotal);
    case Sort::WriteTotal: return total(row.writeTotal);
    case Sort::GpuMemory: return noGraphics ? u"locked"_s : amount(row.gpuMemory);
    case Sort::GpuReserved:
    case Sort::GpuShared:
        if (noGraphics || (row.usesGpu && !row.gpuSplit))
            return noGraphics ? u"locked"_s : u"—"_s;
        return amount(column == Sort::GpuReserved ? row.gpuReserved : row.gpuShared);
    case Sort::Connections: return noNetwork ? u"locked"_s : QString::number(row.connections);
    case Sort::OpenFiles: return noNetwork ? u"locked"_s : QString::number(row.openFiles);
    case Sort::Threads: return QString::number(row.threads);
    case Sort::User: return row.oneUser ? userName(row.user) : u"Several"_s;
    case Sort::Priority: return row.members > 1 ? u"—"_s : QString::number(row.nice);
    case Sort::State: return row.members > 1 ? u"—"_s : stateWord(row.state);
    case Sort::Pid: return row.members > 1 ? u"—"_s : QString::number(pidOf(row));
    case Sort::Name: break;
    }
    return {};
}

}  // namespace

Lines LiveView::frame(int width, int height)
{
    if (width < kMinWidth || height < kMinHeight) {
        Lines out{Line(u"Make the terminal at least %1 × %2."_s.arg(kMinWidth).arg(kMinHeight)), Line(u"q exits."_s, Style::Dim)};
        while (out.size() < height)
            out.append(Line());
        for (Line &line : out)
            line = line.fitted(width);
        return out.first(std::max(0, height));
    }
    const bool side = width >= kSidebarFrom;
    const int rows = height - 4;
    const int bodyWidth = side ? width - kSidebar - 1 : width;
    m_height = rows;
    const Lines content = body(bodyWidth - 2, rows);
    const Lines pages = side ? sidebar(rows) : Lines();
    const auto rule = [&](QChar join) {
        return Line(side ? QString(kSidebar, u'─') + join + QString(bodyWidth, u'─') : QString(width, u'─'), Style::Dim);
    };
    Lines out{header(width).fitted(width), rule(u'┬')};
    for (int i = 0; i < rows; ++i) {
        Line line;
        if (side)
            line.add((i < pages.size() ? pages[i] : Line()).fitted(kSidebar)).add(u"│"_s, Style::Dim);
        line.add(u" "_s).add((i < content.size() ? content[i] : Line()).fitted(bodyWidth - 2)).add(u" "_s);
        out.append(line);
    }
    out.append(rule(u'┴'));
    out.append(footer().fitted(width));
    return out;
}

Line LiveView::header(int width) const
{
    const Device *const cpu = firstOf(u"cpu"_s);
    const QString up = text(cpu, u"system.uptime"_s);
    Line line(u" Argussweep"_s, Style::Bold);
    if (width < kSidebarFrom)
        line.add(u"  "_s).add(page().title, Style::Current);
    else
        line.add(u"  "_s + joined({QSysInfo::machineHostName(), up.isEmpty() ? QString() : u"up "_s + up}), Style::Dim);
    Line end;
    if (m_admin != nullptr && m_admin->unlocked()) {
        const int left = m_admin->secondsLeft();
        end.add(u"Unlocked %1:%2"_s.arg(left / 60).arg(left % 60, 2, 10, QChar(u'0')), Style::Gpu).add(u"  U lock "_s, Style::Dim);
    } else {
        end.add(u"Standard access"_s, Style::Warn).add(m_admin != nullptr ? u"  U unlock "_s : u" "_s, Style::Dim);
    }
    const int gap = width - line.width() - end.width();
    if (gap > 0)
        line.add(QString(gap, u' ')).add(end);
    return line;
}

Lines LiveView::sidebar(int height) const
{
    Lines out;
    int current = 0;
    bool hardware = false;
    const QList<const PageDef *> pages = shownPages();
    for (qsizetype i = 0; i < pages.size(); ++i) {
        const PageDef *const entry = pages[i];
        const QString key = i < kPageKeys.size() ? QString(kPageKeys[i]) : u" "_s;
        if (entry->hardware && !hardware) {
            out.append(Line(u" Hardware"_s, Style::Dim));
            hardware = true;
        }
        if (entry->id == m_page) {
            current = int(out.size());
            out.append(Line().left(u"▌"_s + key + u' ' + entry->title, kSidebar, Style::Current));
        } else {
            out.append(Line(u" "_s + key + u' ', Style::Dim).add(entry->title));
        }
    }
    // A short screen shows the part around the open page.
    return out.mid(std::clamp(current - height / 2, 0, std::max(0, int(out.size()) - height)), height);
}

Line LiveView::footer() const
{
    switch (m_mode) {
    case Mode::Confirm: return Line(u' ' + m_question + u' ', Style::Warn).add(hintLine({{u"y"_s, u"yes"_s}, {u"any other key"_s, u"no"_s}}));
    case Mode::Priority:
        return Line(u" Priority of %1:"_s.arg(m_question))
            .add(hintLine({{u"1"_s, u"high (admin)"_s}, {u"2"_s, u"normal"_s}, {u"3"_s, u"low"_s}, {u"4"_s, u"only when idle"_s}, {u"Esc"_s, u"cancel"_s}}));
    case Mode::Filter: return hintLine({{u"type"_s, u"to filter"_s}, {u"Enter"_s, u"keep"_s}, {u"Esc"_s, u"clear"_s}});
    case Mode::List: return hintLine({{u"↑↓"_s, u"scroll"_s}, {u"Esc"_s, u"back"_s}});
    case Mode::Help: return hintLine({{u"any key"_s, u"back"_s}});
    case Mode::Columns:
        return hintLine({{u"↑↓←→"_s, u"choose"_s}, {u"Space"_s, u"show/hide"_s}, {u"- +"_s, u"width"_s}, {u"d"_s, u"as at the start"_s},
                         {u"Esc"_s, u"done"_s}});
    case Mode::Browse: break;
    }
    if (m_source.state() == MonitorSource::State::Unavailable)
        return Line(u" The monitor service does not answer; trying again."_s, Style::Warn).add(hintLine({{u"q"_s, u"exit"_s}}));
    if (!m_message.isEmpty())
        return Line(u' ' + m_message, Style::Bold);
    QList<Hint> hints{{u"q"_s, u"exit"_s}, {u"?"_s, u"help"_s}, {u"Tab"_s, u"page"_s}};
    if (m_page == u"apps") {
        hints += {{u"c"_s, u"columns"_s}};
        if (m_scrolls)
            hints += {{u"←→"_s, u"scroll"_s}};
        hints += {{u"/"_s, u"filter"_s}, {u"s"_s, u"sort"_s}, {u"Enter"_s, u"open"_s}, {u"k"_s, u"quit app"_s}, {u"K"_s, u"force"_s},
                  {u"p"_s, u"pause"_s}, {u"r"_s, u"priority"_s}, {u"g"_s, u"group"_s}};
    }
    else if (m_page == u"services")
        hints += {{u"↑↓"_s, u"choose"_s}, {u"/"_s, u"filter"_s}};
    else {
        hints += {{u"↑↓"_s, u"page"_s}, {u"PgDn"_s, u"scroll"_s}};
        if (page().programs)
            hints += {{u"a"_s, u"apps using it"_s}};
    }
    return hintLine(hints);
}

Lines LiveView::body(int width, int height)
{
    if (m_mode == Mode::Help)
        return help();
    if (m_mode == Mode::List)
        return listing(width, height);
    if (m_mode == Mode::Columns)
        return columnList(width, height);
    if (m_page == u"apps")
        return apps(width, height);
    if (m_page == u"services")
        return services(width, height);
    const Lines all = m_page == u"overview" ? overview(width) : m_page == u"cpu" ? processor(width) : hardware(page(), width);
    m_scroll = std::clamp(m_scroll, 0, std::max(0, int(all.size()) - height));
    Lines out = all.mid(m_scroll, height);
    if (m_scroll + height < all.size())
        out.last() = Line(u"▼ more: PgDn"_s, Style::Dim);
    return out;
}

Lines LiveView::help()
{
    const QList<Hint> keys{{u"Tab, Shift+Tab"_s, u"next, previous page (↑↓ if no list)"_s},
                           {u"1-9 0 b d e…"_s, u"the page with this key in the sidebar"_s},
                           {u"PgUp PgDn"_s, u"scroll"_s},
                           {u"/"_s, u"filter a list (Apps, Services)"_s},
                           {u"Esc"_s, u"clear the filter and the choice"_s},
                           {u"s  g"_s, u"Apps: next sort column; group by app"_s},
                           {u"Enter"_s, u"Apps: open and close an app"_s},
                          {u"c"_s, u"Apps: choose columns and widths"_s},
                          {u"← →"_s, u"Apps: see more columns sideways"_s},
                           {u"p  k  K  r"_s, u"Apps: pause, quit, force quit, priority"_s},
                           {u"t  f  n"_s, u"Apps, on a process: threads, all open, net"_s},
                           {u"a"_s, u"Hardware page: the apps that use it"_s},
                           {u"U"_s, u"unlock or lock other users' processes"_s},
                           {u"q"_s, u"exit"_s}};
    Lines out{Line(u"Keys"_s, Style::Bold), Line()};
    for (const Hint &key : keys)
        out.append(Line().left(key.first, 16, Style::Bold).add(key.second));
    return out;
}

Lines LiveView::topApps(const QString &title, Sort sort, int width, int count) const
{
    const QList<Row> all = buildRows(processes(), m_groups, {.sort = sort}, 0);
    Lines out{Line(title, Style::Bold)};
    double top = 0;
    const int name = std::clamp(width - 24, 8, 24);
    const int barWidth = std::clamp(width - name - 14, 4, 20);
    for (const Row &row : all) {
        if (row.collection)
            continue;
        const double value = sort == Sort::Memory ? double(row.memory) : sort == Sort::Gpu ? row.gpu : sort == Sort::Drive ? row.drive
                             : sort == Sort::Network ? row.network : row.cpu;
        if (value <= 0 || out.size() > count)
            break;
        if (top <= 0)
            top = value;
        const QString unit = sort == Sort::Memory ? u"bytes"_s : sort == Sort::Drive ? u"bytes/s"_s : sort == Sort::Network ? u"net-bytes/s"_s : u"percent"_s;
        out.append(Line().left(row.name, name).add(u" "_s).add(bar(value / top, barWidth, page().style == Style::Bold ? (sort == Sort::Memory ? Style::Memory : Style::Cpu) : page().style))
                       .right(formatNumber(unit, value, m_units), 13));
    }
    if (out.size() == 1)
        out.append(Line(processes().isEmpty() ? u"Measuring…"_s : u"Nothing right now."_s, Style::Dim));
    return out;
}

Lines LiveView::overview(int width) const
{
    const Device *const cpu = firstOf(u"cpu"_s), *const memory = firstOf(u"memory"_s), *const swap = firstOf(u"swap"_s), *const gpu = firstOf(u"gpu"_s);
    if (cpu == nullptr || memory == nullptr)
        return {Line(u"Measuring…"_s, Style::Dim)};
    const bool two = width >= 72;
    const int half = two ? (width - 1) / 2 : width;
    const int graph = half - 4;
    Lines out;
    const auto pair = [&](const Lines &first, const Lines &second) {
        if (two && !second.isEmpty())
            out += beside(first, half, second);
        else
            out += first + second;
    };
    const QString power = std::isfinite(number(cpu, u"cpu.power")) ? text(cpu, u"cpu.power"_s) : QString();
    Lines processorBody{Line(text(cpu, u"cpu.usage"_s), Style::Bold)
                            .add(u"   "_s + joined({shown(u"celsius", number(cpu, u"cpu.temperature"), m_units), shown(u"hertz", number(cpu, u"cpu.frequency"), m_units), power}), Style::Dim)};
    processorBody += area(history(cpu, u"cpu.usage"_s), graph, 4, 100, Style::Cpu);
    const QString swapUsed = swap == nullptr ? QString() : text(swap, u"swap.used"_s);
    Lines memoryBody{Line(text(memory, u"memory.used"_s), Style::Bold)
                         .add(u" of "_s + text(memory, u"memory.total"_s) + (swapUsed.isEmpty() ? QString() : u"    swap "_s + swapUsed), Style::Dim)};
    memoryBody += area(history(memory, u"memory.usage"_s), graph, 4, 100, Style::Memory);
    pair(card(u"Processor"_s, half, processorBody, Style::Cpu), card(u"Memory"_s, half, memoryBody, Style::Memory));

    Lines graphics, network;
    if (gpu != nullptr) {
        // The card's name is the box's title, as the adapter's is: the line has room for both parts of the memory.
        const QString reserved = text(gpu, u"gpu.vram.used"_s), shared = text(gpu, u"gpu.shared.used"_s);
        const QString held = joined({reserved.isEmpty() ? QString() : u"reserved "_s + reserved,
                                       shared.isEmpty() ? QString() : u"shared "_s + shared});
        Lines inside{Line(text(gpu, u"gpu.usage"_s), Style::Bold).add(u"   "_s + held, Style::Dim)};
        inside += area(history(gpu, u"gpu.usage"_s), graph, 3, 100, Style::Gpu);
        graphics = card(u"Graphics · "_s + gpu->name, half, inside, Style::Gpu);
    }
    // The adapter that carried the most lately.
    const Device *adapter = nullptr;
    double busiest = -1;
    for (const Device *each : devicesOf({u"net"_s})) {
        double sum = 0;
        for (const QString &metric : {u"net.receive.rate"_s, u"net.send.rate"_s})
            for (const double value : history(each, metric))
                sum += std::isfinite(value) ? value : 0;
        if (sum > busiest)
            adapter = each, busiest = sum;
    }
    if (adapter != nullptr) {
        const History &received = history(adapter, u"net.receive.rate"_s);
        Lines inside{Line(u"↓ "_s, Style::Network).add(text(adapter, u"net.receive.rate"_s), Style::Bold).add(u"    ↑ "_s, Style::Network)
                         .add(text(adapter, u"net.send.rate"_s), Style::Bold)};
        inside += area(received, graph, 3, niceCeiling(u"net-bytes/s", largest(received), m_units), Style::Network);
        network = card(u"Network · "_s + adapter->name, half, inside, Style::Network);
    }
    if (graphics.isEmpty())
        out += network;
    else
        pair(graphics, network);

    const QList<const Device *> volumes = devicesOf({u"volume"_s});
    if (!volumes.isEmpty()) {
        const auto root = std::ranges::find(volumes, u"/"_s, [](const Device *each) { return each->name; });
        const Device *const volume = root == volumes.cend() ? volumes.first() : *root;
        const QString node = text(volume, u"volume.device"_s);
        const Device *disk = nullptr;
        for (const Device *each : devicesOf({u"disk"_s}))
            if (const QString name = text(each, u"disk.node"_s); disk == nullptr || (!name.isEmpty() && node.startsWith(name)))
                disk = each;
        const double used = number(volume, u"volume.usage");
        const QString free = text(volume, u"volume.free"_s);
        const QString activity = disk == nullptr ? QString()
                                                 : joined({text(disk, u"disk.busy"_s) + u" active"_s, u"↓ "_s + text(disk, u"disk.read.rate"_s),
                                                           u"↑ "_s + text(disk, u"disk.write.rate"_s)});
        out += card(u"Drive · "_s + volume->name, two ? 2 * half + 1 : half,
                    {bar(used / 100, std::clamp(width - 80, 10, 30), Style::Drive)
                         .add(u"  "_s + joined({text(volume, u"volume.usage"_s) + u" used"_s, free.isEmpty() ? QString() : free + u" free"_s, activity}))},
                    Style::Drive);
    }
    out.append(Line());
    pair(topApps(u"Top: processor"_s, Sort::Cpu, half - 2, kTopApps), topApps(u"Top: memory"_s, Sort::Memory, half - 2, kTopApps));
    return out;
}

Lines LiveView::processor(int width) const
{
    const Device *const cpu = firstOf(u"cpu"_s);
    if (cpu == nullptr)
        return {Line(u"Measuring…"_s, Style::Dim)};
    const int inner = width - 4;
    Line parts(text(cpu, u"cpu.usage"_s), Style::Bold);
    parts.add(u"   "_s + joined({u"apps "_s + text(cpu, u"cpu.usage.user"_s), u"kernel "_s + text(cpu, u"cpu.usage.kernel"_s),
                                 u"interrupts "_s + text(cpu, u"cpu.usage.interrupts"_s), u"waiting for drives "_s + text(cpu, u"cpu.iowait"_s)}), Style::Dim);
    Lines activity{parts};
    activity += area(history(cpu, u"cpu.usage"_s), inner, 6, 100, Style::Cpu);
    Lines out = card(u"Activity"_s, width, activity, Style::Cpu);

    const QList<const Device *> threads = devicesOf({u"cpu-thread"_s});
    if (!threads.isEmpty()) {
        const int across = inner >= 72 ? 2 : 1;
        const int down = (int(threads.size()) + across - 1) / across;
        const int cell = (inner - 2 * (across - 1)) / across;
        Lines inside;
        for (int row = 0; row < down; ++row) {
            Line line;
            for (int column = 0; column < across; ++column) {
                const int i = row + column * down;
                if (i >= threads.size())
                    break;
                if (column > 0)
                    line.add(u"  "_s);
                const Device *const thread = threads[i];
                line.right(QString::number(i), 3, Style::Dim).add(u" "_s).add(bar(number(thread, u"cpu.usage") / 100, std::max(4, cell - 22), Style::Cpu))
                    .right(text(thread, u"cpu.usage"_s), 6).right(text(thread, u"cpu.frequency"_s), 12, Style::Dim);
            }
            inside.append(line);
        }
        out += card(u"Logical processors"_s, width, inside, Style::Cpu);
    }

    const QStringList above{u"cpu.usage"_s, u"cpu.usage.user"_s, u"cpu.usage.kernel"_s, u"cpu.usage.interrupts"_s, u"cpu.iowait"_s,
                            u"cpu.cores"_s, u"cpu.threads"_s};
    Device rest = *cpu;
    rest.readings.removeIf([&](const Reading &reading) { return above.contains(reading.id); });
    const QString name = joined({cpu->name, text(cpu, u"cpu.cores"_s) + u" cores"_s, text(cpu, u"cpu.threads"_s) + u" threads"_s});
    rest.name = name;
    out += deviceCard(page(), rest, width);
    out.append(Line());
    out += topApps(u"What uses the processor"_s, Sort::Cpu, std::min(width, 70), kPageApps);
    return out;
}

Lines LiveView::deviceCard(const PageDef &page, const Device &device, int width) const
{
    const int inner = width - 4;
    Lines body;
    QStringList drawn;
    for (const QString &metric : page.graphs) {
        const Reading *const reading = device.find(metric);
        if (reading == nullptr || reading->status != ReadingStatus::Ok)
            continue;
        drawn.append(metric);
        const QString unit = shownUnit(m_source.catalogue().value(metric));
        const History &values = history(&device, metric);
        const double ceiling = unit == u"percent" ? 100 : niceCeiling(unit, largest(values), m_units);
        body.append(Line(label(metric) + u"  "_s, Style::Dim).add(text(&device, metric), Style::Bold));
        body += area(values, inner, 2, ceiling, page.style == Style::Bold ? Style::Cpu : page.style);
    }
    const auto factsOf = [this](const Device &of, const QStringList &left) {
        QList<std::pair<QString, QString>> facts;
        for (const Reading &reading : of.readings)
            if (!left.contains(reading.id) && reading.status != ReadingStatus::Unsupported)
                if (const QString value = text(&of, reading.id); !value.isEmpty())
                    facts.append({label(reading.id), value});
        return facts;
    };
    body += factRows(factsOf(device, drawn), inner);
    QString title = device.name;
    if (device.kind == u"disk") {
        if (const QString node = text(&device, u"disk.node"_s); !node.isEmpty() && !title.contains(node))
            title += u" · "_s + node;
        const auto health = std::ranges::find_if(m_devices, [&](const Device &each) { return each.kind == u"drive-health" && each.parent == device.id; });
        if (health != m_devices.cend()) {
            const double level = number(&*health, u"disk.health_level");  // 0 good, 1 watch, 2 act now
            const Style colour = !std::isfinite(level) ? Style::Dim : level > 0 ? Style::Warn : Style::Drive;
            body.append(Line());
            bool first = true;
            for (const QString &line : wrapped(text(&*health, u"disk.health"_s), inner - 10)) {
                body.append(Line(first ? u"Health  "_s : u"        "_s, Style::Dim).add(first ? u"● "_s : u"  "_s, colour).add(line, colour));
                first = false;
            }
            // What the drive's own readings say already, such as its temperature, is not said twice.
            QStringList left{u"disk.health"_s, u"disk.health_level"_s};
            for (const Reading &reading : device.readings)
                if (reading.status == ReadingStatus::Ok)
                    left.append(reading.id);
            body += factRows(factsOf(*health, left), inner);
        }
    }
    if (body.isEmpty())
        return {};
    return card(title, width, body, page.style);
}

Lines LiveView::deviceTable(const TableDef &table, int width) const
{
    QList<const Device *> devices = devicesOf(table.kinds);
    if (devices.isEmpty())
        return {};
    QStringList metrics = table.metrics;
    constexpr int kColumn = 16, kName = 20;
    while (!metrics.isEmpty() && width - kColumn * metrics.size() < kName)
        metrics.removeLast();
    // Largest first when the first column is a number: the busiest interrupt, the largest module.
    if (!metrics.isEmpty() && std::isfinite(number(devices.first(), metrics.first()))) {
        const auto value = [&](const Device *device) {
            const double found = number(device, metrics.first());
            return std::isfinite(found) ? found : -std::numeric_limits<double>::infinity();
        };
        std::ranges::stable_sort(devices, std::greater{}, value);
    }
    const int name = metrics.isEmpty() ? std::min(34, width / 2) : int(width - kColumn * metrics.size());
    Line head;
    head.left(table.title, name, Style::Bold);
    for (const QString &metric : std::as_const(metrics))
        head.left(u' ' + label(metric), kColumn, Style::Dim);
    Lines out{Line(), head};
    for (const Device *device : std::as_const(devices)) {
        Line line;
        line.left(device->name, name);
        if (metrics.isEmpty()) {
            QStringList values;
            for (const Reading &reading : device->readings)
                if (reading.status == ReadingStatus::Ok)
                    values.append(label(reading.id) + u' ' + text(device, reading.id));
            line.add(u' ' + joined(values));
        }
        for (const QString &metric : std::as_const(metrics))
            line.add(u" "_s).left(device->find(metric) == nullptr ? u"—"_s : text(device, metric), kColumn - 1);
        out.append(line);
    }
    return out;
}

Lines LiveView::hardware(const PageDef &page, int width) const
{
    Lines out{Line(page.subtitle, Style::Dim)};
    for (const Device *device : devicesOf(page.cards)) {
        Device titled = *device;
        if (titled.kind == u"linux")  // it has the same name as the kernel's card above
            titled.name = u"Build and startup"_s;
        out += deviceCard(page, titled, width);
    }
    for (const TableDef &table : page.tables)
        out += deviceTable(table, width);
    if (out.size() == 1)
        out.append(Line(m_source.settled() ? u"Nothing is reported here."_s : u"Measuring…"_s, Style::Dim));
    if (page.programs) {
        out.append(Line());
        out += topApps(u"What uses it"_s, *page.programs, std::min(width, 70), kPageApps);
    }
    return out;
}

Lines LiveView::services(int width, int height)
{
    QList<const Device *> found = devicesOf({u"service"_s});
    if (!m_serviceFilter.isEmpty())
        found.removeIf([this](const Device *service) {
            return !service->name.contains(m_serviceFilter, Qt::CaseInsensitive) && !text(service, u"service.description"_s).contains(m_serviceFilter, Qt::CaseInsensitive);
        });
    const auto rank = [this](const Device *service) {
        const QString state = text(service, u"service.state"_s);
        return state.startsWith(u"Fail") ? 0 : state == u"Running" ? 1 : 2;
    };
    std::ranges::sort(found, [&](const Device *a, const Device *b) {
        const int first = rank(a), second = rank(b);
        return first != second ? first < second : a->name.compare(b->name, Qt::CaseInsensitive) < 0;
    });
    const int startup = width >= 90 ? 30 : 0;
    constexpr int kState = 10, kMemory = 11;
    const int name = width - kState - kMemory - startup;
    Line filter(u"Filter: "_s, Style::Dim);
    filter.add(m_serviceFilter + (m_mode == Mode::Filter ? u"▏"_s : QString()));
    Line head;
    head.left(u"SERVICE"_s, name, Style::Dim).left(u"STATE"_s, kState, Style::Dim);
    if (startup > 0)
        head.left(u"STARTS"_s, startup, Style::Dim);
    head.right(u"MEMORY"_s, kMemory, Style::Dim);
    Lines out{filter, head};
    if (found.isEmpty()) {
        out.append(Line(!m_serviceFilter.isEmpty() ? u"No matching entries."_s : u"Measuring…"_s, Style::Dim));
        return out;
    }
    const int room = std::max(1, height - 3);  // the last line describes the chosen one
    m_service = std::clamp(m_service, 0, int(found.size()) - 1);
    m_listTop = std::clamp(m_listTop, std::max(0, m_service - room + 1), m_service);
    for (int i = m_listTop; i < std::min<int>(found.size(), m_listTop + room); ++i) {
        const Device *const service = found[i];
        const QString state = text(service, u"service.state"_s);
        const Reading *const memory = service->find(u"service.memory");
        Line line;
        const QString called = service->name.endsWith(u".service") ? service->name.chopped(8) : service->name;  // as the window names it
        line.left(called + (service->id.startsWith(u"service:user:") ? u"  (yours)"_s : QString()), name - 1).add(u" "_s)
            .left(state, kState, rank(service) == 0 ? Style::Warn : rank(service) == 1 ? Style::Drive : Style::Dim);
        if (startup > 0)
            line.left(text(service, u"service.startup"_s), startup, Style::Dim);
        line.right(memory != nullptr && memory->status == ReadingStatus::Ok ? text(service, u"service.memory"_s) : u"—"_s, kMemory);
        out.append(i == m_service ? line.selected() : line);
    }
    while (out.size() < height - 1)
        out.append(Line());
    out.append(Line(text(found[m_service], u"service.description"_s), Style::Dim));
    return out;
}

Lines LiveView::apps(int width, int height)
{
    const QList<Row> all = rows();
    const int index = chosenIndex(all);
    const bool side = width >= kPanelFrom && index >= 0;
    const int table = side ? width - kPanel - 1 : width;

    Line filter(u"Filter: "_s, Style::Dim);
    filter.add(m_choice.filter + (m_mode == Mode::Filter ? u"▏"_s : QString()));
    const QString grouping = m_choice.grouped ? u"group by app ✓"_s : u"every process"_s;
    filter = filter.fitted(table - columns(grouping)).add(grouping, Style::Dim);

    const bool chosen = !m_layout.columns.isEmpty();
    // A width the person set is kept. The others grow with their figures, so that none is cut or touches its neighbour.
    m_drawnWidths.clear();
    for (const ColumnDef &column : columnDefs()) {
        int needed = column.width;
        if (column.id != Sort::User && column.id != Sort::State)  // words are cut instead
            for (const Row &row : all)
                needed = std::max(needed, columns(cellText(row, column.id, m_units)) + 1);
        m_drawnWidths.insert(column.key, m_layout.widths.value(column.key, needed));
    }
    const auto widthOf = [this](const ColumnDef &column) { return m_drawnWidths.value(column.key); };
    QList<const ColumnDef *> wanted;
    for (const ColumnDef &column : columnDefs())
        if (chosen ? m_layout.columns.contains(column.key) : column.id <= Sort::Network)
            wanted.append(&column);
    int sum = 0;
    for (const ColumnDef *column : std::as_const(wanted))
        sum += widthOf(*column);
    const int nameSet = m_layout.widths.value(u"name"_s, 0);  // 0: what the columns leave
    const int least = nameSet > 0 ? std::min(nameSet, kLeastName) : kLeastName;
    if (!chosen) {  // as many of the usual columns as fit
        while (table - sum < std::max(least, std::min(nameSet, table - 2 * widthOf(*wanted.first()))) && wanted.size() > 2)
            sum -= widthOf(*wanted.takeLast());
        m_fitted.clear();
        for (const ColumnDef *column : std::as_const(wanted))
            m_fitted.append(column->key);
    }

    // What does not fit is reached sideways; the name stays.
    int name = nameSet > 0 ? nameSet : std::max(kLeastName, table - sum);
    m_scrolls = name + sum > table;
    int first = 0, last = int(wanted.size());  // the columns shown: from `first` to before `last`
    if (m_scrolls) {
        name = std::clamp(nameSet > 0 ? nameSet : kLeastName, 8, std::max(8, table - kMore - 12));
        const int room = table - name - kMore;
        const auto fitsFrom = [&](int from) {
            int used = 0, to = from;
            while (to < wanted.size() && (to == from || used + widthOf(*wanted[to]) <= room))
                used += widthOf(*wanted[to++]);
            return to;
        };
        int furthest = 0;  // from here on all of the rest fit
        while (fitsFrom(furthest) < wanted.size())
            ++furthest;
        if (m_followSort) {
            const auto sorted = std::ranges::find(wanted, m_choice.sort, [](const ColumnDef *column) { return column->id; });
            if (const int at = int(sorted - wanted.begin()); sorted != wanted.end()) {
                m_columnAt = std::min(m_columnAt, at);
                while (at >= fitsFrom(m_columnAt))
                    ++m_columnAt;
            }
        }
        m_columnAt = std::clamp(m_columnAt, 0, furthest);
        first = m_columnAt;
        last = fitsFrom(first);
        if (nameSet == 0) {  // the room that is left goes to the name
            int used = 0;
            for (int i = first; i < last; ++i)
                used += widthOf(*wanted[i]);
            name = std::max(name, table - kMore - used);
        }
    } else {
        m_columnAt = 0;
    }
    m_followSort = false;
    m_nameWidth = name;

    Line head;
    const QString before = first > 0 ? u"◀ %1"_s.arg(first) : QString();
    head.left(u"  NAME"_s + (m_choice.sort == Sort::Name ? u" ▲"_s : QString()), name - columns(before), Style::Dim).add(before, Style::Bold);
    for (int i = first; i < last; ++i) {
        const ColumnDef &column = *wanted[i];
        const bool sorted = m_choice.sort == column.id;
        QString title = column.title + speedMark(column, m_units);
        if (sorted)  // the unit makes way for the arrow
            title = (columns(title) + 2 < widthOf(column) ? title : column.title) + u" ▼"_s;
        head.right(title, widthOf(column), sorted ? Style::Bold : Style::Dim);
    }
    if (last < wanted.size())
        head.right(u"▶ %1"_s.arg(wanted.size() - last), kMore, Style::Bold);

    Lines out{filter, Line(), head};
    if (all.isEmpty()) {
        out.append(Line(processes().isEmpty() ? u"Measuring…"_s : u"No matching entries."_s, Style::Dim));
    } else {
        const int room = std::max(1, height - 3);
        m_listTop = std::clamp(m_listTop, std::max(0, index - room + 1), index);
        m_listTop = std::min(m_listTop, std::max(0, int(all.size()) - room));
        for (int i = m_listTop; i < std::min<int>(all.size(), m_listTop + room); ++i) {
            const Row &row = all[i];
            const QString start = !m_choice.grouped ? u"  "_s : row.group ? (row.open ? u"▾ "_s : u"▸ "_s) : u"    "_s;
            const QString count = row.group ? u" (%1)"_s.arg(row.members) : QString();
            const QString paused = row.stopped ? u"  paused"_s : QString();
            // The count and the word stand right behind the name, not at the far end of the column.
            const QString shownName = cut(row.name, std::max(1, name - 1 - columns(start) - columns(count) - columns(paused)));
            Line line = Line(start).add(shownName).add(count, Style::Dim).add(paused, Style::Warn).fitted(name);
            for (int c = first; c < last; ++c) {
                const ColumnDef &column = *wanted[c];
                QString value = cellText(row, column.id, m_units);
                if (column.id == Sort::User || column.id == Sort::State)
                    value = cut(value, widthOf(column) - 1);  // words must not run into the column before
                line.right(value, widthOf(column), value == u"locked" ? Style::Dim : Style::Plain);
            }
            line = line.fitted(table);
            out.append(i == index ? line.selected() : line);
        }
    }
    return side ? beside(out, table, panel(all[index], kPanel, height)) : out;
}

Lines LiveView::columnList(int width, int height) const
{
    const QStringList shownNow = shownColumns();
    const int count = int(columnDefs().size()) + 1, down = (count + 1) / 2;
    const auto cell = [&](int i) {
        Line line;
        if (i >= count)
            return line;
        const ColumnDef *const column = i == 0 ? nullptr : &columnDefs()[i - 1];
        const bool on = column == nullptr || shownNow.contains(column->key);
        const int set = column == nullptr ? m_layout.widths.value(u"name"_s, 0) : m_drawnWidths.value(column->key, column->width);
        line.add(on ? u"[x] "_s : u"[ ] "_s).left(column == nullptr ? u"Name"_s : column->label, 16)
            .right(set > 0 ? QString::number(set) : u"auto"_s, 4, Style::Dim);
        return i == m_pick ? line.selected() : line;
    };
    Lines inside;
    for (int row = 0; row < down; ++row)
        inside.append(cell(row).fitted(24).add(u"  "_s).add(cell(row + down)));
    // A short screen shows the part around the marked one.
    const int room = std::max(1, height - 2);
    const int top = std::clamp(m_pick % down - room / 2, 0, std::max(0, down - room));
    return card(u"Columns"_s, std::min(width, 54), inside.mid(top, room));
}

Lines LiveView::panel(const Row &row, int width, int height) const
{
    const int inner = width - 4;
    const History cpu = m_rowHistory.value(rowId(row) + u"/cpu"_s), memory = m_rowHistory.value(rowId(row) + u"/memory"_s);
    Lines body{Line(u"Processor  "_s, Style::Dim).add(row.waiting == row.members ? u"-"_s : formatNumber(u"percent", row.cpu, m_units), Style::Bold)};
    body += area(cpu, inner, 3, std::max(10.0, largest(cpu)), Style::Cpu);
    body.append(Line(u"Memory     "_s, Style::Dim).add(formatNumber(u"bytes", double(row.memory), m_units), Style::Bold));
    body += area(memory, inner, 2, largest(memory) * 1.1, Style::Memory);
    body.append(Line());
    const auto field = [&](const QString &name, const QString &value) { body.append(Line().left(name, 12, Style::Dim).add(value)); };
    const auto graphicsMemory = [&] {
        if (!row.usesGpu)
            return;
        field(u"GPU memory"_s, formatNumber(u"bytes", double(row.gpuMemory), m_units));
        if (row.gpuSplit) {
            field(u"  reserved"_s, formatNumber(u"bytes", double(row.gpuReserved), m_units));
            field(u"  shared"_s, formatNumber(u"bytes", double(row.gpuShared), m_units));
        }
    };
    const auto process = std::ranges::find(processes(), row.key, &Process::key);
    if (row.group) {
        // As in the table: a value that Linux hides is "locked", one with no second reading yet a dash.
        const auto known = [&](bool locked, const QString &value) { return locked ? u"locked"_s : row.waiting == row.members ? u"-"_s : value; };
        field(u"Processes"_s, QString::number(row.members));
        if (row.members == 1) {
            field(u"State"_s, stateWord(row.state));
            field(u"Priority"_s, QString::number(row.nice));
        }
        field(u"Graphics"_s, known(row.networkLocked == row.members && !row.usesGpu && row.app != kKernelApp, formatNumber(u"percent", row.gpu, m_units)));
        graphicsMemory();
        field(u"Drive"_s, known(row.driveLocked == row.members, formatNumber(u"bytes/s", row.drive, m_units)));
        field(u"Network"_s, known(row.networkLocked == row.members, formatNumber(u"net-bytes/s", row.network, m_units)));
    } else if (process != processes().cend()) {
        field(u"State"_s, stateWord(process->state));
        field(u"User"_s, userName(process->user));
        field(u"Threads"_s, QString::number(process->threads));
        field(u"Priority"_s, QString::number(process->nice));
        field(u"Connections"_s, (process->flags & DevicesDenied) != 0 ? u"locked"_s : QString::number(process->connections));
        if (m_detailsOf == row.key)
            for (const QString &metric : {u"process.open_files"_s, u"process.cpu_time"_s, u"process.exe"_s, u"process.cwd"_s})
                for (const Reading &reading : m_details)
                    if (reading.id == metric && reading.status == ReadingStatus::Ok) {
                        const QString name = metric == u"process.open_files" ? u"All open"_s : label(metric), value = formatReading(reading, m_source.catalogue().value(metric), m_units);
                        if (columns(name) < 12 && columns(value) <= inner - 12) {
                            field(name, value);
                        } else {  // a long one, such as a path, gets a line of its own
                            body.append(Line(name, Style::Dim));
                            body.append(Line(u"  "_s + value));
                        }
                    }
    }
    if (!row.group)
        graphicsMemory();
    if (!row.group)
        field(u"On drives"_s, row.networkLocked == row.members ? u"locked"_s : QString::number(row.openFiles));
    const int room = std::max(0, height - 2);
    if (!row.group && room > 4) {
        body = body.mid(0, room - 1);
        body.append(Line(u"t"_s, Style::Bold).add(u" threads "_s, Style::Dim).add(u"f"_s, Style::Bold).add(u" open "_s, Style::Dim)
                        .add(u"n"_s, Style::Bold).add(u" net"_s, Style::Dim));
    }
    const QString title = row.group ? row.name : u"%1 · %2"_s.arg(row.name).arg(row.key.pid);
    return card(title, width, body.mid(0, room));
}

Lines LiveView::listing(int width, int height)
{
    Lines out{Line(u"%1 · %2 · %3"_s.arg(m_listing.name).arg(m_listing.process.pid).arg(m_listing.list), Style::Bold)};
    if (!m_listing.read)
        return out + Lines{Line(u"Reading…"_s, Style::Dim)};
    const TextTable &table = m_listing.table;
    QList<int> widths;
    for (qsizetype i = 0; i < table.columns.size(); ++i) {
        int widest = columns(table.columns[i]);
        for (const QStringList &row : table.rows)
            widest = std::max(widest, columns(row.value(i)));
        // The last column takes what is left, so that a long path is cut at the edge and nothing else is.
        int taken = 0;
        for (const int before : std::as_const(widths))
            taken += before + 2;
        widths.append(std::min(widest, i + 1 == table.columns.size() ? std::max(8, width - taken) : 40));
    }
    const auto joinedRow = [&](const QStringList &values, Style style) {
        Line line;
        for (qsizetype i = 0; i < widths.size(); ++i)
            line.add(i > 0 ? u"  "_s : QString()).left(values.value(i), widths[i], style);
        return line;
    };
    out.append(joinedRow(table.columns, Style::Dim));
    const int room = std::max(1, height - 2);
    m_listing.scroll = std::clamp(m_listing.scroll, 0, std::max(0, int(table.rows.size()) - room));
    for (const QStringList &row : table.rows.mid(m_listing.scroll, room))
        out.append(joinedRow(row, Style::Plain));
    if (table.rows.isEmpty() && !table.columns.isEmpty())
        out.append(Line(u"Nothing."_s, Style::Dim));
    return out;
}

}  // namespace argussweep::cli
