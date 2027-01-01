// The live view of argussweepctl, fed with made-up readings: what it shows at every size, and what its keys do.
#include "cli/live.h"
#include "cli/terminal.h"

#include <QSignalSpy>
#include <QTest>

using namespace argussweep::client;
using namespace argussweep::cli;
using namespace Qt::StringLiterals;

// Readings that a test sets, and the changes it was asked to make.
class FakeSource final : public MonitorSource {
public:
    void want(const QStringList &topics, int) override { m_topics = topics; }
    State state() const override { return State::Live; }
    const Catalogue &catalogue() const override { return m_catalogue; }
    const QList<Device> &devices() const override { return m_devices; }
    const QList<Process> &processes() const override { return m_processes; }
    void details(QObject *, const ProcessKey &, Answer<QList<Reading>> answer) override { answer(QList<Reading>()); }
    void list(QObject *, const ProcessKey &, const QString &, Answer<TextTable> answer) override
    {
        answer(TextTable{{u"Number"_s, u"Opened"_s}, {{u"1"_s, u"/a/\x1b[2Jpath"_s}}, false});
    }
    void control(QObject *, const ProcessKey &process, const QString &action, const QString &argument, Answer<bool> answer) override
    {
        asked.append(u"%1 %2 %3"_s.arg(action).arg(process.pid).arg(argument).trimmed());
        answer(true);
    }
    // One reading of every wanted kind.
    void sample()
    {
        Q_EMIT devicesChanged();
        Q_EMIT processesChanged();
    }

    QStringList m_topics, asked;
    Catalogue m_catalogue;
    QList<Device> m_devices;
    QList<Process> m_processes;
};

namespace {

Reading number(const QString &id, double value) { return {id, ReadingStatus::Ok, value}; }
Reading words(const QString &id, const QString &value) { return {id, ReadingStatus::Ok, value}; }  // a text reading

// A small computer: one of each thing that a page shows, and a few programs.
void fill(FakeSource &source)
{
    for (const auto &[id, unit] : std::initializer_list<std::pair<QString, QString>>{{u"cpu.usage"_s, u"percent"_s}, {u"memory.used"_s, u"bytes"_s},
                                                                                    {u"memory.usage"_s, u"percent"_s}, {u"net.receive.rate"_s, u"bytes/s"_s}})
        source.m_catalogue.insert(id, {id, id, unit, {}, {}, {}, {}});
    source.m_devices = {
        {u"cpu"_s, u"cpu"_s, {}, u"A processor with a very long name that does not fit anywhere at all"_s, {number(u"cpu.usage"_s, 19), number(u"cpu.threads"_s, 2)}},
        {u"cpu:0"_s, u"cpu-thread"_s, {}, u"Thread 0"_s, {number(u"cpu.usage"_s, 10)}},
        {u"cpu:1"_s, u"cpu-thread"_s, {}, u"Thread 1"_s, {number(u"cpu.usage"_s, 90)}},
        {u"memory"_s, u"memory"_s, {}, u"Memory"_s, {number(u"memory.usage"_s, 40), number(u"memory.used"_s, 5e9), number(u"memory.total"_s, 16e9)}},
        {u"gpu:0"_s, u"gpu"_s, {}, u"Graphics"_s, {number(u"gpu.usage"_s, 1)}},
        {u"net:w"_s, u"net"_s, {}, u"Wi-Fi"_s, {number(u"net.receive.rate"_s, 1e6), number(u"net.send.rate"_s, 1e3)}},
        {u"disk:a"_s, u"disk"_s, {}, u"Drive"_s, {number(u"disk.busy"_s, 2), words(u"disk.node"_s, u"/dev/sda"_s)}},
        {u"health:a"_s, u"drive-health"_s, u"disk:a"_s, u"Drive health"_s,
         {words(u"disk.health"_s, u"Watch: some reads could not be corrected, so keep a second copy of what matters"_s),
          number(u"disk.health_level"_s, 1), number(u"disk.temperature"_s, 41)}},
        {u"volume:1"_s, u"volume"_s, {}, u"/"_s, {number(u"volume.usage"_s, 35), words(u"volume.format"_s, u"ext4"_s)}},
        {u"service:system:a.service"_s, u"service"_s, {}, u"a.service"_s, {words(u"service.state"_s, u"Running"_s)}},
        {u"service:user:b.service"_s, u"service"_s, {}, u"b.service"_s, {words(u"service.state"_s, u"Failed"_s)}},
        {u"usb:1"_s, u"usb"_s, {}, u"A mouse \x1b]0;title\a"_s, {words(u"device.type"_s, u"mouse"_s)}},
    };
    const auto process = [](quint32 pid, quint32 parent, const QString &name, const QString &app, double cpu, quint32 flags = 0) {
        Process p;
        p.key = {pid, pid};
        p.parent = parent;
        p.name = name;
        p.app = app;
        p.state = u"S"_s;
        p.cpu = cpu;
        p.memory = pid * 1'000'000ULL;
        p.flags = flags;
        return p;
    };
    source.m_processes = {process(10, 1, u"editor"_s, u"org.example.editor"_s, 5), process(11, 10, u"helper"_s, u"org.example.editor"_s, 2),
                          process(20, 1, u"daemon"_s, u"unit:daemon.service"_s, 1), process(30, 1, u"bad\x1b[2J\u202ename"_s, u"org.example.bad"_s, 0.5),
                          process(40, 2, u"kworker"_s, {}, 0.1, KernelThread)};
}

// The screen as one text.
QString screen(LiveView &view, int width = 110, int height = 32)
{
    QStringList out;
    for (const Line &line : view.frame(width, height))
        out.append(line.plain());
    return out.join(u'\n');
}

void press(LiveView &view, Key key) { view.press({key}); }  // one key that is not a letter
// Letters, one after the other.
void type(LiveView &view, const QString &text)
{
    for (const QChar c : text)
        view.press({Key::Text, c});
}

}  // namespace

class TestLive : public QObject {
    Q_OBJECT
private Q_SLOTS:
    // What the person chose in the window is how the terminal writes it too.
    void theChosenUnitsAreUsed()
    {
        FakeSource source;
        fill(source);
        source.m_catalogue.insert(u"cpu.temperature"_s, {u"cpu.temperature"_s, u"cpu.temperature"_s, u"celsius"_s, {}, {}, {}, {}});
        source.m_devices[0].readings.append(number(u"cpu.temperature"_s, 50));
        source.m_processes[0].send = 2'000'000;
        LiveView view(source, nullptr);
        view.setUnits({.memory = {DataUnit::Decimal}, .networkSpeed = {DataUnit::Decimal}, .temperature = TemperatureUnit::Fahrenheit});
        view.start();
        source.sample();
        source.sample();
        type(view, u"1"_s);
        QVERIFY(screen(view).contains(u"122 °F"_s));
        QVERIFY(!screen(view).contains(u"°C"_s));
        type(view, u"2"_s);
        const QString apps = screen(view, 140);
        QVERIFY2(apps.contains(u"NET/s"_s) && apps.contains(u"2.0M"_s), qPrintable(apps));
        QVERIFY2(apps.contains(u"MB"_s) && !apps.contains(u"MiB"_s), qPrintable(apps));
    }
    void everyPageFitsEverySize()
    {
        FakeSource source;
        fill(source);
        LiveView view(source, nullptr);
        view.start();
        source.sample();
        source.sample();
        const QList<QSize> sizes{{50, 10}, {60, 12}, {80, 24}, {110, 32}, {220, 60}};
        for (const PageDef &page : pageDefs()) {
            for (const QSize &size : sizes) {
                const Lines lines = view.frame(size.width(), size.height());
                QCOMPARE(lines.size(), size.height());
                for (const Line &line : lines) {
                    QVERIFY2(line.width() == size.width(), qPrintable(u"%1 at %2: %3"_s.arg(page.id).arg(size.width()).arg(line.plain())));
                    for (const QChar c : line.plain())
                        QVERIFY2(c >= u' ' && c.category() != QChar::Other_Format, qPrintable(page.id));
                }
            }
            press(view, Key::Tab);
        }
    }
    void pagesWithoutHardwareAreLeftOut()
    {
        FakeSource source;
        fill(source);
        LiveView view(source, nullptr);
        view.start();
        source.sample();
        const QString shown = screen(view);
        QVERIFY(shown.contains(u"Graphics"_s) && shown.contains(u"Processor"_s));
        QVERIFY(!shown.contains(u"Battery"_s) && !shown.contains(u"Bluetooth"_s));
    }
    void processesAreGroupedAndSorted()
    {
        FakeSource source;
        fill(source);
        AppGroups groups;
        RowChoice choice;
        QList<Row> rows = buildRows(source.m_processes, groups, choice, 5000);
        QCOMPARE(rows.first().app, u"org.example.editor"_s);
        QCOMPARE(rows.first().members, 2);
        QCOMPARE(rows.first().cpu, 7.0);
        QCOMPARE(rows.first().roots, QList<ProcessKey>{ProcessKey(10, 10)});  // the other one is its child
        QCOMPARE(std::ranges::find(rows, kKernelApp, &Row::app)->memory, quint64(5000));
        choice.open = {u"org.example.editor"_s};
        rows = buildRows(source.m_processes, groups, choice, 0);
        QCOMPARE(rows.at(1).name, u"editor"_s);
        QCOMPARE(rows.at(2).name, u"helper"_s);
        choice.sort = Sort::Memory;
        QCOMPARE(buildRows(source.m_processes, groups, choice, 0).first().app, kKernelApp);  // 40 MB, the most
        choice.filter = u"20"_s;
        rows = buildRows(source.m_processes, groups, choice, 0);
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows.last().name, u"daemon"_s);
    }
    void valuesNotKnownYetAreNotZero()
    {
        FakeSource source;
        fill(source);
        source.m_processes = {source.m_processes.first()};
        source.m_processes.first().flags = RatesWaiting;
        LiveView view(source, nullptr);
        view.start();
        source.sample();
        type(view, u"2"_s);
        const QString shown = screen(view, 200);  // wide enough for the whole name
        const qsizetype at = shown.indexOf(u"▸ org.example.editor"_s);
        QVERIFY(at >= 0);
        const QString row = shown.mid(at, shown.indexOf(u'\n', at) - at);
        QVERIFY2(row.contains(u" - "_s) && !row.contains(u"0.0%"_s), qPrintable(row));
    }
    void quittingAsksFirstAndOnlyYesDoesIt()
    {
        FakeSource source;
        fill(source);
        LiveView view(source, nullptr);
        view.start();
        source.sample();
        type(view, u"2k"_s);
        QVERIFY(screen(view).contains(u"Quit org.example.editor (2 processes)?"_s));
        press(view, Key::Enter);
        QVERIFY(source.asked.isEmpty());
        type(view, u"ky"_s);
        QCOMPARE(source.asked, QStringList{u"quit 10"_s});  // the main process ends the rest
        source.asked.clear();
        type(view, u"Ky"_s);
        QCOMPARE(source.asked, (QStringList{u"force-quit 10"_s, u"force-quit 11"_s}));
    }
    void servicesAreNotEndedAllAtOnce()
    {
        FakeSource source;
        fill(source);
        LiveView view(source, nullptr);
        view.start();
        source.sample();
        type(view, u"2/daemon"_s);
        press(view, Key::Enter);
        type(view, u"Ky"_s);
        QVERIFY(source.asked.isEmpty());
        QVERIFY(screen(view).contains(u"cannot be changed all at once"_s));
    }
    void aProcessCanBePausedAndGivenAPriority()
    {
        FakeSource source;
        fill(source);
        LiveView view(source, nullptr);
        view.start();
        source.sample();
        type(view, u"2/11"_s);
        press(view, Key::Enter);
        press(view, Key::Down);
        type(view, u"pr3"_s);
        QCOMPARE(source.asked, (QStringList{u"pause 11"_s, u"set-priority 11 10"_s}));
        type(view, u"f"_s);
        const QString shown = screen(view);
        QVERIFY(shown.contains(u"/a/?[2Jpath"_s));  // a name cannot command the terminal
        press(view, Key::Escape);
        QVERIFY(screen(view).contains(u"NAME"_s));
    }
    void failedServicesComeFirst()
    {
        FakeSource source;
        fill(source);
        LiveView view(source, nullptr);
        view.start();
        source.sample();
        type(view, u"3"_s);
        const QString shown = screen(view);
        QVERIFY(source.m_topics.contains(u"services"_s));
        // Named as the window names them, without ".service".
        QVERIFY2(!shown.contains(u".service"_s), qPrintable(shown));
        QVERIFY(shown.indexOf(u"b  (yours)"_s) >= 0 && shown.indexOf(u"b  (yours)"_s) < shown.indexOf(u"│ a "_s));
    }
    // Long figures, as kibibits are, are not cut: the column grows.
    void longFiguresAreNotCut()
    {
        FakeSource source;
        fill(source);
        source.m_processes[0].memory = 12'000'000'000ULL;
        const UnitChoices units{.memory = {DataUnit::Bits, Magnitude::Kilo}};
        LiveView view(source, nullptr);
        view.setUnits(units);
        view.start();
        source.sample();
        type(view, u"2"_s);
        const QString expected = formatNumber(u"bytes", 12'011'000'000.0, units);  // the editor and its helper
        for (const int width : {80, 140}) {
            const QString shown = screen(view, width);
            QVERIFY2(shown.contains(u' ' + expected), qPrintable(expected + u'\n' + shown));
        }
    }
    void theHelpIsNotCut()
    {
        FakeSource source;
        fill(source);
        LiveView view(source, nullptr);
        view.start();
        source.sample();
        type(view, u"?"_s);
        for (const int width : {60, 80}) {
            const QString shown = screen(view, width, 24);
            QVERIFY(shown.contains(u"Keys"_s));
            for (const QString &line : shown.split(u'\n'))
                QVERIFY2(!line.trimmed().endsWith(u'…'), qPrintable(line));
        }
    }
    void aDriveAndItsHealthShareABox()
    {
        FakeSource source;
        fill(source);
        LiveView view(source, nullptr);
        view.start();
        source.sample();
        type(view, u"8"_s);  // after overview, apps, services, kernel, processor, memory and graphics
        const QString shown = screen(view, 80, 40);
        QVERIFY2(shown.contains(u"Drive · /dev/sda"_s) && !shown.contains(u"Drive health"_s), qPrintable(shown));
        QVERIFY2(shown.contains(u"Health  ● Watch:"_s) && shown.contains(u"what matters"_s), qPrintable(shown));  // not cut
        QVERIFY(!shown.contains(u"disk.health_level"_s));
    }
    void everyPageHasAKey()
    {
        FakeSource source;
        fill(source);
        LiveView view(source, nullptr);
        view.start();
        source.sample();
        const QString shown = screen(view);
        QVERIFY2(shown.contains(u"9 Network"_s) && shown.contains(u"0 Devices"_s), qPrintable(shown));  // beside their names
        type(view, u"9"_s);
        QVERIFY(screen(view).contains(u"Traffic of each adapter."_s));
        type(view, u"1"_s);
        QVERIFY(screen(view).contains(u"Top: processor"_s));
    }
    // As in the window: a value that Linux hides is not 0, and an app of one process says what its process says.
    void graphicsMemoryInItsTwoPartsAndFilesOnDrives()
    {
        FakeSource source;
        fill(source);
        Process drawer;
        drawer.key = {88, 88};
        drawer.name = u"drawer"_s;
        drawer.app = u"org.example.drawer"_s;
        drawer.state = u"S"_s;
        drawer.flags = UsesGpu;
        drawer.gpuMemory = 6 * 1024 * 1024;
        drawer.gpuReserved = 1024 * 1024;
        drawer.gpuShared = 5 * 1024 * 1024;
        drawer.gpuSplit = true;
        drawer.openFiles = 7;
        source.m_processes = {drawer};
        LiveView view(source, nullptr);
        view.setTableLayout({.columns = {u"name"_s, u"gpuReserved"_s, u"gpuShared"_s, u"gpuMemory"_s, u"openFiles"_s}});
        view.start();
        source.sample();
        type(view, u"2"_s);
        const QString shown = screen(view, 140);
        QVERIFY2(shown.contains(u"GPU RESERVED"_s) && shown.contains(u"GPU SHARED"_s) && shown.contains(u"ON DRIVES"_s), qPrintable(shown));
        QVERIFY2(shown.contains(u"1.0 MiB"_s) && shown.contains(u"5.0 MiB"_s) && shown.contains(u"6.0 MiB"_s), qPrintable(shown));

        // The parts are not known: a dash, not 0.
        source.m_processes.first().gpuSplit = false;
        source.sample();
        const QStringList lines = screen(view, 140).split(u'\n');
        const auto row = std::ranges::find_if(lines, [](const QString &line) { return line.contains(u"(1)"_s); });
        QVERIFY(row != lines.cend());
        QCOMPARE(row->count(u"—"_s), 2);
    }

    void hiddenValuesAreNotZeroAndOneProcessIsItsApp()
    {
        FakeSource source;
        fill(source);
        Process other;
        other.key = {77, 77};
        other.name = u"other"_s;
        other.app = u"org.example.other"_s;
        other.state = u"T"_s;
        other.nice = 10;
        other.flags = DevicesDenied;
        source.m_processes = {other};
        AppGroups groups;
        RowChoice choice;
        const Row app = buildRows(source.m_processes, groups, choice, 0).first();
        QVERIFY(app.group && app.stopped);
        QCOMPARE(app.nice, 10);
        QCOMPARE(app.state, u"T"_s);

        LiveView view(source, nullptr);
        view.setTableLayout({.columns = {u"name"_s, u"gpu"_s, u"gpuMemory"_s, u"priority"_s, u"state"_s, u"pid"_s}});
        view.start();
        source.sample();
        type(view, u"2"_s);
        const QStringList lines = screen(view, 120).split(u'\n');
        const auto row = std::ranges::find_if(lines, [](const QString &line) { return line.contains(u"(1)"_s); });
        QVERIFY(row != lines.cend());
        QCOMPARE(row->count(u"locked"_s), 2);  // graphics and graphics memory
        QVERIFY2(row->contains(u"10"_s) && row->contains(u"Paused"_s) && row->contains(u"77"_s), qPrintable(*row));
        QVERIFY2(!row->contains(u"0.0%"_s), qPrintable(*row));
    }
    void columnsAreChosenSizedAndScrolled()
    {
        FakeSource source;
        fill(source);
        LiveView view(source, nullptr);
        view.start();
        source.sample();
        type(view, u"2"_s);
        screen(view, 80, 24);
        QSignalSpy kept(&view, &LiveView::layoutChanged);
        // The second half of the list starts beside the name: in its order, "Open files" and "Threads".
        type(view, u"c"_s);
        press(view, Key::Right);
        for (int i = 0; i < 6; ++i)
            press(view, Key::Down);
        type(view, u" "_s);
        press(view, Key::Down);
        type(view, u" "_s);
        press(view, Key::Escape);
        QCOMPARE(kept.count(), 2);
        QVERIFY(view.tableLayout().columns.contains(u"openFiles"_s) && view.tableLayout().columns.contains(u"threads"_s));
        QString shown = screen(view, 80, 24);
        QVERIFY2(shown.contains(u"▶ "_s) && !shown.contains(u"THREADS"_s), qPrintable(shown));
        for (int i = 0; i < 20; ++i) {
            press(view, Key::Right);
            shown = screen(view, 80, 24);
        }
        QVERIFY2(shown.contains(u"◀ "_s) && shown.contains(u"THREADS"_s) && shown.contains(u"NAME"_s) && !shown.contains(u"▶ "_s),
                 qPrintable(shown));
        // A wider window needs no movement.
        shown = screen(view, 220, 24);
        QVERIFY(shown.contains(u"CPU"_s) && shown.contains(u"THREADS"_s) && !shown.contains(u"◀ "_s));
        // The name's width, then back to how it was at the start.
        type(view, u"c"_s);
        for (int i = 0; i < 30; ++i)
            press(view, Key::Up);  // the name is the first of the list
        press(view, Key::Left);
        type(view, u"-"_s);
        QVERIFY(view.tableLayout().widths.value(u"name"_s) > 0);
        type(view, u"d"_s);
        QVERIFY(view.tableLayout().columns.isEmpty() && view.tableLayout().widths.isEmpty());
    }
    void aKeptLayoutIsNotTrusted()
    {
        const TableLayout layout = sensible({{u"threads"_s, u"nothing"_s, u"cpu"_s}, {{u"cpu"_s, 5000}, {u"name"_s, -3}, {u"x"_s, 9}}});
        QCOMPARE(layout.columns, (QStringList{u"name"_s, u"cpu"_s, u"threads"_s}));
        QCOMPARE(layout.widths, (QHash<QString, int>{{u"cpu"_s, 40}}));
    }
    void keysOfTheTerminal()
    {
        const QList<KeyPress> keys = readKeys(u"a\x1b[A\x1b[6~\x1b[Z\t\r\x7f\x1b[15~q\x1b"_s);
        QList<Key> found;
        for (const KeyPress &key : keys)
            found.append(key.key);
        QCOMPARE(found, (QList<Key>{Key::Text, Key::Up, Key::PageDown, Key::BackTab, Key::Tab, Key::Enter, Key::Backspace, Key::Text, Key::Escape}));
        QCOMPARE(keys.at(7).text, QChar(u'q'));  // the key before it, F5, does nothing
    }
};

QTEST_GUILESS_MAIN(TestLive)
#include "test_live.moc"
