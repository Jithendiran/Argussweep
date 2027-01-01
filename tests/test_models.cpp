#include "device_models.h"
#include "process_inspector.h"
#include "product.h"
#include "process_actions.h"
#include "process_model.h"
#include "service_actions.h"
#include "service_model.h"
#include "session.h"

#include <QAbstractItemModelTester>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVirtualObject>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QDir>
#include <QImage>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <random>
#include <unistd.h>

using namespace argussweep;
using namespace argussweep::app;
using namespace Qt::StringLiterals;

namespace {

// Fixed values instead of a computer.
class FakeSource final : public client::MonitorSource {
public:
    client::Catalogue m_catalogue;
    QList<client::Device> m_devices;
    QList<client::Process> m_processes;
    QStringList m_topics;
    QHash<quint32, client::SourceError> m_refusals;
    QList<client::Reading> m_details;  // of every process that is not refused
    QStringList m_log;
    bool m_settled = true;

    void want(const QStringList &topics, int) override { m_topics = topics; }
    State state() const override { return State::Live; }
    bool settled() const override { return m_settled; }
    const client::Catalogue &catalogue() const override { return m_catalogue; }
    const QList<client::Device> &devices() const override { return m_devices; }
    const QList<client::Process> &processes() const override { return m_processes; }
    void details(QObject *, const client::ProcessKey &key, client::Answer<QList<client::Reading>> answer) override
    {
        if (m_refusals.contains(key.pid))  // as the service answers: the values are there, but locked
            answer(QList<client::Reading>{{u"process.cwd"_s, client::ReadingStatus::NeedsAdmin, 0.0}});
        else
            answer(m_details);
    }
    void list(QObject *, const client::ProcessKey &key, const QString &, client::Answer<client::TextTable> answer) override
    {
        if (m_refusals.contains(key.pid))
            answer(std::unexpected(m_refusals.value(key.pid)));
        else
            answer({});
    }
    void control(QObject *, const client::ProcessKey &key, const QString &action, const QString &, client::Answer<bool> answer) override
    {
        m_log.append(u"%1 %2"_s.arg(action).arg(key.pid));
        if (m_refusals.contains(key.pid))
            answer(std::unexpected(m_refusals.value(key.pid)));
        else
            answer(true);
    }
    void show(const QList<client::Process> &processes)
    {
        m_processes = processes;
        Q_EMIT processesChanged();
    }
    // New readings, as the service sends them.
    void report(const QList<client::Device> &devices)
    {
        m_devices = devices;
        Q_EMIT devicesChanged();
    }
    void settle(bool settled)
    {
        m_settled = settled;
        Q_EMIT settledChanged();
    }
};

// A reading with a value.
client::Reading reading(const QString &id, const QVariant &value) { return {id, client::ReadingStatus::Ok, value}; }

// A process of an app, with made-up but plausible use.
client::Process process(quint32 pid, const char *name, const char *app, double cpu, quint32 user = getuid())
{
    client::Process p;
    p.key = {pid, pid * 100ULL};
    p.name = QString::fromUtf8(name);
    p.app = QString::fromUtf8(app);
    p.cpu = cpu;
    p.memory = pid * 1024;
    p.user = user;
    p.state = u"S"_s;
    return p;
}

// The names of all rows, from top to bottom.
QStringList names(const QAbstractItemModel &model)
{
    const int role = model.roleNames().key("name");
    QStringList out;
    for (int i = 0; i < model.rowCount(); ++i)
        out.append(model.index(i, 0).data(role).toString());
    return out;
}

// Stands in for systemd on the private bus of this test, so that no real service is ever touched.
class FakeSystemd : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.systemd1.Manager")
public:
    QStringList calls;
public Q_SLOTS:
    QDBusObjectPath StartUnit(const QString &name, const QString &mode) { return act(u"start"_s, name, mode); }
    QDBusObjectPath StopUnit(const QString &name, const QString &mode) { return act(u"stop"_s, name, mode); }
    QDBusObjectPath RestartUnit(const QString &name, const QString &mode) { return act(u"restart"_s, name, mode); }
    void ThawUnit(const QString &name) { act(u"continue"_s, name, u"-"_s); }

private:
    QDBusObjectPath act(const QString &verb, const QString &name, const QString &mode)
    {
        calls.append(u"%1 %2 %3"_s.arg(verb, name, mode));
        if (name == u"refused.service")
            sendErrorReply(QDBusError::AccessDenied, u"not allowed"_s);
        return QDBusObjectPath(u"/org/freedesktop/systemd1/job/1"_s);
    }
};

// Stands in for the administrator helper on the private bus of this test: unlocks, and lists one open file.
class FakeHelper : public QDBusVirtualObject {
public:
    QStringList asked;
    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &bus) override
    {
        asked.append(message.member());
        if (message.member() == u"Unlock")
            return bus.send(message.createReply());
        if (message.member() == u"GetProcessList")
            return bus.send(message.createReply({QStringList{u"Opened"_s}, QVariant::fromValue(QList<QStringList>{{u"/a/file"_s}}), false}));
        return false;
    }
};

}  // namespace

class TestModels : public QObject {
    Q_OBJECT
    QTemporaryDir m_folder;
    FakeSource m_source;
    client::AdminAccess m_admin{QDBusConnection(u"none"_s)};
    std::unique_ptr<Session> m_session;

    // The settings as another start of the app would read them.
    std::unique_ptr<argussweep::app::Settings> saved() const
    {
        return std::make_unique<argussweep::app::Settings>(KSharedConfig::openConfig(m_folder.filePath(u"testrc"_s)));
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        // KDE finds menu entries through this file, which a computer without a desktop does not have.
        QVERIFY(QDir(m_folder.path()).mkpath(u"menus"_s));
        QFile menu(m_folder.filePath(u"menus/applications.menu"_s));
        QVERIFY(menu.open(QIODevice::WriteOnly));
        menu.write("<Menu><Name>Applications</Name><DefaultAppDirs/><DefaultDirectoryDirs/><Include><All/></Include></Menu>");
        qputenv("XDG_CONFIG_DIRS", m_folder.path().toUtf8());
        qunsetenv("XDG_MENU_PREFIX");
        // One program with a menu entry and an icon. KDE reads the entries once, so it is there before the first question.
        const auto folder = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
        QVERIFY(QDir().mkpath(folder));
        QImage picture(16, 16, QImage::Format_ARGB32);
        picture.fill(Qt::red);
        const QString icon = m_folder.filePath(u"icon.png"_s);
        QVERIFY(picture.save(icon));
        QFile entry(folder + u"/org.example.Painted.desktop"_s);
        QVERIFY(entry.open(QIODevice::WriteOnly));
        entry.write("[Desktop Entry]\nType=Application\nName=Painted App\nExec=true\nIcon=" + icon.toUtf8() + "\n");
        entry.close();
        // Two entries for one program, as a browser ships them: one hidden, under the name the desktop starts it by.
        for (const auto &[file, more] : std::initializer_list<std::pair<QString, QByteArray>>{
                 {u"org.example.Twin"_s, "Exec=twin %U\nNoDisplay=true\n"}, {u"example-twin"_s, "Exec=twin %U\n"}, {u"org.example.OtherTwin"_s, "Exec=other\n"}}) {
            QFile twin(folder + u'/' + file + u".desktop"_s);
            QVERIFY(twin.open(QIODevice::WriteOnly));
            twin.write("[Desktop Entry]\nType=Application\nName=Twin App\n" + more);
        }
    }
    void cleanupTestCase()
    {
        for (const char *name : {"org.example.Painted", "org.example.Twin", "example-twin", "org.example.OtherTwin"})
            QFile::remove(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + u'/' + QString::fromLatin1(name) + u".desktop"_s);
    }
    // One program with two menu entries is one app; a second program that only has the same name is not.
    void twoEntriesOfOneProgramAreOneApp()
    {
        ProcessModel model;
        m_source.show({process(1, "browser", "org.example.Twin", 2), process(2, "handler", "example-twin", 1), process(3, "other", "org.example.OtherTwin", 0.5)});
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(names(model).first(), u"Twin App"_s);
        QCOMPARE(model.index(0, 0).data(ProcessModel::AppRole).toString(), u"example-twin"_s);  // the entry the menu shows
        QCOMPARE(model.keysOf(0).size(), 2);
    }
    void init() { m_session = std::make_unique<Session>(m_source, m_admin, KSharedConfig::openConfig(m_folder.filePath(u"testrc"_s))); }
    void cleanup()
    {
        m_session.reset();
        m_source.m_refusals.clear();
        m_source.m_log.clear();
        m_source.m_devices.clear();
        m_source.m_processes.clear();
        m_source.m_settled = true;
    }

    void historyUsesElapsedTime()
    {
        auto *const history = m_session->history();
        auto *const settings = m_session->settings();
        QCOMPARE(settings->historySeconds(), 60);
        settings->setHistorySeconds(30);
        argussweep::app::Settings saved(KSharedConfig::openConfig(m_folder.filePath(u"testrc"_s)));
        QCOMPARE(saved.historySeconds(), 30);
        settings->setHistorySeconds(60);

        m_source.m_devices = {{u"gpu:card0"_s, u"gpu"_s, {}, u"Graphics"_s,
                               {{u"gpu.vram.used"_s, client::ReadingStatus::Ok, 42.0}}}};
        Q_EMIT m_source.devicesChanged();
        QTest::qWait(30);
        settings->setIntervalMs(5000);
        m_source.m_devices.front().readings.front().value = 54.0;
        Q_EMIT m_source.devicesChanged();
        const auto series = history->samples(u"gpu:card0"_s, u"gpu.vram.used"_s, 30);
        QCOMPARE(series.size(), 2);
        QCOMPARE(series.front().y(), 42.0);
        QVERIFY(series.front().x() >= 20.0);
        QCOMPARE(series.back(), QPointF(0, 54.0));
        QCOMPARE(history->samples(u"gpu:card0"_s, u"gpu.vram.used"_s, 0).size(), 1);
        settings->setIntervalMs(1000);
        m_source.m_devices.clear();
    }

    // One value for each refresh interval, and never more than the chosen time holds, however often readings arrive.
    void historyKeepsAFixedNumberOfValues()
    {
        auto *const history = m_session->history();
        auto *const settings = m_session->settings();
        double value = 0;
        const auto read = [&](int after) {
            QTest::qWait(after);
            m_source.m_devices = {{u"gpu:card1"_s, u"gpu"_s, {}, u"Graphics"_s, {{u"gpu.usage"_s, client::ReadingStatus::Ok, ++value}}}};
            Q_EMIT m_source.devicesChanged();
        };
        const auto kept = [&] { return history->samples(u"gpu:card1"_s, u"gpu.usage"_s, settings->historySeconds()); };
        settings->setIntervalMs(1000);
        read(5);
        read(100);
        read(100);
        read(100);
        QCOMPARE(kept().size(), 2);  // the one from the start, and the newest
        QCOMPARE(kept().front().y(), 1.0);
        QCOMPARE(kept().back(), QPointF(0, 4.0));

        settings->setIntervalMs(500);
        for (int i = 0; i < 4; ++i)
            read(520);
        QCOMPARE(kept().size(), 5);  // the newest of before is far enough from the first one to stay
        settings->setHistorySeconds(settings->minHistorySeconds());  // 10 seconds at 5: three values
        settings->setIntervalMs(5000);
        read(5);
        QCOMPARE(kept().size(), 3);
        QCOMPARE(kept().back().y(), value);
        settings->setHistorySeconds(60);
        settings->setIntervalMs(1000);
        m_source.m_devices.clear();
    }

    void sortingAndHolding()
    {
        ProcessModel model;
        const QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setGrouped(false);
        m_source.show({process(1, "a", "", 1), process(2, "b", "", 5), process(3, "c", "", 3)});
        QCOMPARE(names(model), (QStringList{u"b"_s, u"c"_s, u"a"_s}));
        model.setHoldOrder(true);
        m_source.show({process(1, "a", "", 9), process(3, "c", "", 3), process(4, "d", "", 8)});
        QCOMPARE(names(model), (QStringList{u"c"_s, u"a"_s, u"d"_s}));  // rows stay, the ended one goes, the new one is last
        QCOMPARE(model.index(1, 0).data(ProcessModel::CpuNumberRole).toDouble(), 9.0);
        model.sortBy(ProcessModel::ByName);
        QCOMPARE(names(model), (QStringList{u"a"_s, u"c"_s, u"d"_s}));
        model.sortBy(ProcessModel::ByName);
        QCOMPARE(names(model), (QStringList{u"d"_s, u"c"_s, u"a"_s}));
    }
    void groups()
    {
        ProcessModel model;
        const QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        m_source.show({process(1, "web", "org.example.Web", 2), process(2, "tab", "org.example.Web", 3), process(3, "cupsd", "unit:cups.service", 4),
                       process(4, "other", "", 1)});
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(names(model).first(), u"org.example.Web"_s);
        QCOMPARE(model.index(0, 0).data(ProcessModel::CpuNumberRole).toDouble(), 5.0);
        QCOMPARE(model.keysOf(0).size(), 2);
        QCOMPARE(model.keysOf(99).size(), 0);
        QCOMPARE(model.index(1, 0).data(ProcessModel::AppRole).toString(), u"services"_s);
        QVERIFY(model.keysOf(1).isEmpty());  // ending all background services would end the session
        // A program without a picture of its own has our drawing, never the theme's idea of one.
        QCOMPARE(model.index(1, 0).data(ProcessModel::IconRole).toString(), u"glyph:services"_s);
        QCOMPARE(model.index(2, 0).data(ProcessModel::IconRole).toString(), u"glyph:program"_s);
        model.toggleGroup(u"org.example.Web"_s);
        QCOMPARE(names(model).mid(1, 2), (QStringList{u"tab"_s, u"web"_s}));
        QCOMPARE(model.keysOf(1).size(), 1);
        model.setSearch(u"cups"_s);
        QCOMPARE(names(model).last(), u"cupsd"_s);  // a search opens the group it is found in
        model.setSearch({});
        model.setShow(ProcessModel::WithApps);
        QCOMPARE(model.property("processCount").toInt(), 2);
    }
    void expandingUpdatesOnlyTheGroup()
    {
        ProcessModel model;
        m_source.show({process(1, "browser", "browser", 8), process(2, "worker", "browser", 1), process(3, "editor", "editor", 2)});
        const QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        const QSignalSpy inserted(&model, &QAbstractItemModel::rowsInserted);
        model.toggleGroup(u"browser"_s);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(changed.first().at(0).value<QModelIndex>().row(), 0);
        QCOMPARE(changed.first().at(1).value<QModelIndex>().row(), 0);
        QCOMPARE(inserted.size(), 2);
        QVERIFY(reset.isEmpty());
        model.setSearch(u"browser "_s);
        QCOMPARE(model.property("search").toString(), u"browser "_s);
        model.toggleGroup(u"browser"_s);
        QCOMPARE(model.rowCount(), 1);
    }
    void aGroupShowsWhoseItIs()
    {
        ProcessModel model;
        const auto user = [&] { return model.index(0, 0).data(ProcessModel::UserRole).toString(); };
        m_source.show({process(1, "web", "org.example.Web", 2), process(2, "tab", "org.example.Web", 3)});
        const QString mine = user();
        QVERIFY(!mine.isEmpty());
        m_source.show({process(1, "web", "org.example.Web", 2), process(2, "tab", "org.example.Web", 3, 0)});
        QVERIFY(user() != mine);
    }
    void theKernelHasMemoryAsAGroup()
    {
        ProcessModel model;
        client::Process thread = process(2, "kswapd0", "", 1, 0);
        thread.flags = client::KernelThread;
        m_source.m_devices = {{u"memory"_s, u"memory"_s, {}, u"Memory"_s, {{u"memory.kernel"_s, client::ReadingStatus::Ok, 5.0 * 1024 * 1024}}}};
        Q_EMIT m_source.devicesChanged();
        m_source.show({thread, process(9, "app", "app", 0)});
        QCOMPARE(model.index(0, 0).data(ProcessModel::MemoryRole).toString(), u"5.0 MiB"_s);
        model.toggleGroup(u"kernel"_s);
        QCOMPARE(names(model).value(1), u"kswapd0"_s);
        QCOMPARE(model.index(1, 0).data(ProcessModel::MemoryRole).toString(), u"—"_s);  // not "0 B": it has none of its own
        model.setShow(ProcessModel::KernelThreads);
        QCOMPARE(model.property("processCount").toInt(), 1);
        m_source.m_devices.clear();
    }
    void onlyTheUsersOfOnePart()
    {
        ProcessModel model;
        const QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setGrouped(false);
        client::Process idle = process(1, "idle", "", 0), loader = process(2, "loader", "", 0), sender = process(3, "sender", "", 0),
                        drawer = process(4, "drawer", "", 0), player = process(5, "player", "", 0), other = process(6, "other", "", 9, 0);
        loader.readTotal = 3 * 1024 * 1024;
        loader.swap = 2048;
        sender.flags = client::UsesNetwork;
        sender.connections = 2;
        sender.send = 1000;
        drawer.flags = client::UsesGpu;
        drawer.gpuMemory = 4 * 1024 * 1024;
        other.flags = client::IoDenied | client::DevicesDenied;
        m_source.m_devices = {{u"stream:1"_s, u"audio-playing"_s, {}, u"Sound"_s, {{u"media.pid"_s, client::ReadingStatus::Ok, 5.0}}}};
        Q_EMIT m_source.devicesChanged();
        m_source.show({idle, loader, sender, drawer, player, other});
        const auto only = [&](ProcessModel::Show show) {
            model.setShow(show);
            return names(model);
        };
        QCOMPARE(only(ProcessModel::UsesDrives), QStringList{u"loader"_s});
        QCOMPARE(only(ProcessModel::UsesSwap), QStringList{u"loader"_s});
        QCOMPARE(only(ProcessModel::UsesNetwork), QStringList{u"sender"_s});
        QCOMPARE(model.index(0, 0).data(ProcessModel::ConnectionsRole).toString(), u"2"_s);
        QCOMPARE(model.index(0, 0).data(ProcessModel::SendRole).toString(), u"8.0 kbit/s"_s);
        QCOMPARE(only(ProcessModel::UsesGraphics), QStringList{u"drawer"_s});
        QCOMPARE(model.index(0, 0).data(ProcessModel::GpuMemoryRole).toString(), u"4.0 MiB"_s);
        QCOMPARE(only(ProcessModel::UsesMedia), QStringList{u"player"_s});
        QVERIFY(only(ProcessModel::UsesNpu).isEmpty());
        // What Linux hides is said, not shown as nothing.
        QCOMPARE(model.property("lockedCount").toInt(), 1);
        model.setShow(ProcessModel::Everything);
        model.setSearch(u"other"_s);
        for (const auto role : {ProcessModel::ReadRole, ProcessModel::ReadTotalRole, ProcessModel::ReceiveRole, ProcessModel::GpuRole})
            QCOMPARE(model.index(0, 0).data(role).toString(), u"Locked"_s);
        model.setSearch({});
        // Without any speed, what was moved since the start decides the order.
        model.setSortColumn(ProcessModel::ByRead);
        QCOMPARE(names(model).first(), u"loader"_s);
        model.setSortColumn(ProcessModel::ByReceive);
        QCOMPARE(names(model).first(), u"sender"_s);
        model.setLimit(2);
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.property("rowsTotal").toInt(), 6);
        m_source.m_devices.clear();
    }
    void onlyTheProgramsOfOneDevice()
    {
        ProcessModel model;
        const QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setGrouped(false);
        client::Process both = process(1, "both", "", 0), wired = process(2, "wired", "", 0), saver = process(3, "saver", "", 0);
        both.flags = wired.flags = client::UsesNetwork;
        both.uses = {{u"net:wifi"_s, 1000, 10, 2}, {u"net:cable"_s, 5000, 50, 1}};
        both.receive = 6000;
        both.connections = 3;
        wired.uses = {{u"net:cable"_s, 100, 0, 1}};
        saver.uses = {{u"volume:8:0"_s, 0, 0, 4}, {u"volume:259:2"_s, 0, 0, 1}};
        m_source.m_devices = {{u"disk:sda"_s, u"disk"_s, {}, u"SSD"_s, {}},
                              {u"volume:8:0"_s, u"volume"_s, u"disk:sda"_s, u"/media/data"_s, {}},
                              {u"disk:nvme0n1"_s, u"disk"_s, {}, u"NVMe"_s, {}},
                              {u"volume:259:2"_s, u"volume"_s, u"disk:nvme0n1"_s, u"/"_s, {}},
                              {u"disk:sdb"_s, u"disk"_s, {}, u"Empty"_s, {}}};
        Q_EMIT m_source.devicesChanged();
        m_source.show({both, wired, saver});
        const auto text = [&](ProcessModel::Role role) { return model.index(0, 0).data(role).toString(); };

        model.setDevice(u"net:wifi"_s);
        QCOMPARE(names(model), QStringList{u"both"_s});
        QCOMPARE(text(ProcessModel::ReceiveRole), u"8.0 kbit/s"_s);  // of this adapter alone
        QCOMPARE(text(ProcessModel::ConnectionsRole), u"2"_s);
        QCOMPARE(model.keysOf(0).size(), 1);
        model.setDevice(u"net:cable"_s);
        model.setSortColumn(ProcessModel::ByReceive);
        QCOMPARE(names(model), (QStringList{u"both"_s, u"wired"_s}));
        QCOMPARE(text(ProcessModel::ReceiveRole), u"40 kbit/s"_s);

        model.setDevice(u"disk:sda"_s);
        QCOMPARE(names(model), QStringList{u"saver"_s});
        QCOMPARE(text(ProcessModel::OpenFilesRole), u"4"_s);
        model.setDevice(u"disk:nvme0n1"_s);
        QCOMPARE(text(ProcessModel::OpenFilesRole), u"1"_s);
        model.setDevice(u"disk:sdb"_s);
        QVERIFY(names(model).isEmpty());
        model.setDevice({});
        QCOMPARE(model.rowCount(), 3);
        m_source.m_devices.clear();
    }
    void theLimitCountsApps()
    {
        ProcessModel model;
        model.setLimit(1);
        m_source.show({process(1, "web", "org.example.Web", 9), process(2, "tab", "org.example.Web", 3), process(3, "other", "org.example.Other", 1)});
        QCOMPARE(model.rowCount(), 1);
        model.toggleGroup(u"org.example.Web"_s);
        QCOMPARE(model.rowCount(), 3);  // the opened app shows all its processes
        QCOMPARE(model.property("rowsTotal").toInt(), 2);
    }
    // Any list of rows into any other: the tester checks every single signal.
    void randomChanges()
    {
        ProcessModel model;
        const QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        std::mt19937 random(7);
        for (int round = 0; round < 300; ++round) {
            QList<client::Process> all;
            for (quint32 pid = 1; pid < 40; ++pid)
                if (random() % 3 != 0)
                    all.append(process(pid, "p", random() % 2 == 0 ? "one" : "two", random() % 100));
            if (random() % 5 == 0)
                model.toggleGroup(random() % 2 == 0 ? u"one"_s : u"two"_s);
            if (random() % 5 == 0)
                model.setGrouped(random() % 2 == 0);
            model.setHoldOrder(random() % 2 == 0);
            m_source.show(all);
            QCOMPARE(model.property("processCount").toInt(), int(all.size()));
        }
    }
    void actionsAskTheAdministratorOnlyWhenNeeded()
    {
        FakeSource admin;
        ProcessActions actions(m_source, admin);
        QSignalSpy message(&actions, &ProcessActions::message);
        const auto key = [](int pid) { return QVariant(QVariantMap{{u"pid"_s, pid}, {u"start"_s, QString::number(pid * 100)}}); };
        actions.run(u"App"_s, {key(1), key(2)}, u"pause"_s);
        QCOMPARE(m_source.m_log.size(), 2);
        QVERIFY(admin.m_log.isEmpty());
        QCOMPARE(message.count(), 1);

        m_source.m_refusals = {{2, client::SourceError::NeedsAdmin}, {3, client::SourceError::NeedsAdmin}};
        actions.run(u"App"_s, {key(1), key(2), key(3)}, u"pause"_s);
        QCOMPARE(admin.m_log, (QStringList{u"pause 2"_s, u"pause 3"_s}));
        QCOMPARE(message.count(), 2);

        admin.m_log.clear();
        admin.m_refusals = {{2, client::SourceError::Cancelled}};
        actions.run(u"App"_s, {key(2), key(3)}, u"pause"_s);
        QCOMPARE(admin.m_log, QStringList{u"pause 2"_s});  // "no" is asked once, not for every process
        QCOMPARE(message.count(), 2);
    }
    void quitAsksOnlyTheMainProcess()
    {
        FakeSource admin;
        ProcessActions actions(m_source, admin);
        QList<client::Process> all{process(10, "app", "app", 0), process(11, "tab", "app", 0), process(12, "tab's helper", "app", 0)};
        all[1].parent = 10;
        all[2].parent = 11;
        m_source.show(all);
        const ProcessModel model;
        actions.run(u"App"_s, model.keysOf(0), u"quit"_s);
        QCOMPARE(m_source.m_log, QStringList{u"quit 10"_s});
        m_source.m_log.clear();
        actions.run(u"App"_s, model.keysOf(0), u"force-quit"_s);
        QCOMPARE(m_source.m_log.size(), 3);
    }
    void sortingByPriorityAndState()
    {
        ProcessModel model;
        model.setGrouped(false);
        auto a = process(1, "a", "", 1), b = process(2, "b", "", 2), c = process(3, "c", "", 3);
        a.nice = 5;
        b.nice = -5;
        b.state = u"R"_s;
        c.state = u"D"_s;
        m_source.show({a, b, c});
        model.sortBy(ProcessModel::ByPriority);
        QCOMPARE(names(model), (QStringList{u"b"_s, u"c"_s, u"a"_s}));  // the highest priority first
        QCOMPARE(model.index(0, 0).data(ProcessModel::PriorityRole).toString(), u"-5"_s);
        model.sortBy(ProcessModel::ByState);
        QCOMPARE(names(model), (QStringList{u"c"_s, u"b"_s, u"a"_s}));
        QCOMPARE(model.index(1, 0).data(ProcessModel::StateRole).toString(), u"Running"_s);
    }
    // An app of one process says what its process says; of several there is no single answer.
    void anAppOfOneProcessShowsWhatItsProcessDoes()
    {
        ProcessModel model;
        auto first = process(7, "first", "org.example.Alone", 1);
        first.state = u"T"_s;
        first.nice = 10;
        first.flags = client::RatesWaiting;
        m_source.show({first});
        const auto of = [&](int role) { return model.index(0, 0).data(role).toString(); };
        QCOMPARE(of(ProcessModel::StateRole), u"Paused"_s);
        QCOMPARE(of(ProcessModel::PriorityRole), u"10"_s);
        QCOMPARE(of(ProcessModel::PidRole), u"7"_s);
        QVERIFY(model.index(0, 0).data(ProcessModel::PausedRole).toBool());  // its menu then offers "Continue"
        QCOMPARE(of(ProcessModel::CpuRole), u"\u2014"_s);   // no second reading yet: not 0
        QCOMPARE(of(ProcessModel::ReadRole), u"\u2014"_s);

        m_source.show({first, process(8, "second", "org.example.Alone", 1)});
        QCOMPARE(of(ProcessModel::StateRole), u"\u2014"_s);
        QCOMPARE(of(ProcessModel::PriorityRole), u"\u2014"_s);
        QCOMPARE(of(ProcessModel::PidRole), u"0"_s);
        QVERIFY(model.index(0, 0).data(ProcessModel::PausedRole).toBool());  // one of them is paused
        QVERIFY(of(ProcessModel::CpuRole) != u"\u2014"_s);
    }
    // Each table keeps its own columns; a second table is not touched.
    void chosenColumnsAndWidthsAreKept()
    {
        auto *const settings = m_session->settings();
        settings->setColumns(u"all"_s, {u"name"_s, u"cpu"_s, u"state"_s});
        settings->setColumns(u"network"_s, {u"name"_s, u"receive"_s});
        settings->setColumnWidth(u"all"_s, u"cpu"_s, 120);
        settings->setColumnWidth(u"network"_s, u"receive"_s, 80);
        QCOMPARE(saved()->columns().value(u"all"_s).toStringList(), (QStringList{u"name"_s, u"cpu"_s, u"state"_s}));
        QCOMPARE(saved()->columnWidths().value(u"all/cpu"_s).toInt(), 120);
        settings->setColumnWidth(u"all"_s, u"cpu"_s, 0);
        QVERIFY(!settings->columnWidths().contains(u"all/cpu"_s));
        settings->setColumnWidth(u"all"_s, u"cpu"_s, 90);
        settings->resetColumns(u"all"_s);
        QCOMPARE(saved()->columns().keys(), QStringList{u"network"_s});
        QCOMPARE(saved()->columnWidths().keys(), QStringList{u"network/receive"_s});
        settings->resetColumns(u"network"_s);
        QVERIFY(saved()->columns().isEmpty() && saved()->columnWidths().isEmpty());
        settings->setColumns({}, {u"name"_s});  // a table without a name is no table
        QVERIFY(settings->columns().isEmpty());
    }
    void settingsAreSavedAndStayInRange()
    {
        auto *const settings = m_session->settings();
        settings->setColumnTotals(true);
        settings->setGrouped(false);
        settings->setSidebarCollapsed(true);
        settings->setLockMinutes(99);
        settings->setHistorySeconds(1);
        const auto again = saved();
        QVERIFY(again->columnTotals() && !again->grouped() && again->sidebarCollapsed());
        QCOMPARE(again->lockMinutes(), int(argussweep::app::Settings::kMaxLockMinutes));
        QCOMPARE(again->historySeconds(), int(argussweep::app::Settings::kMinHistorySeconds));
        settings->setChoice(argussweep::app::Settings::Temperature, 77);  // no such unit
        settings->setChoice(-1, 0);
        QVERIFY(settings->choices().at(argussweep::app::Settings::Temperature) < 3);
        QSignalSpy changed(settings, &argussweep::app::Settings::changed);
        settings->setGrouped(false);  // what it is already
        QVERIFY(changed.isEmpty());
        settings->setGrouped(true);
        settings->setColumnTotals(false);
        settings->setSidebarCollapsed(false);
        settings->setLockMinutes(argussweep::app::Settings::kDefaultLockMinutes);
        settings->setHistorySeconds(argussweep::app::Settings::kDefaultHistorySeconds);
    }
    // Someone may have edited the file, or it was damaged: the app starts, with values that make sense.
    void aDamagedSettingsFile()
    {
        const QString path = m_folder.filePath(u"damagedrc"_s);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[General]\nIntervalMs=-5\nHistorySeconds=nonsense\nLockMinutes=100000\nTemperature=9\nMemoryUnit=-1\n"
                   "[ColumnWidths]\nall/cpu=-4\nall/memory=99999999\nall/name=200\n[Columns]\nall=\n\0\xff[\n");
        file.close();
        const argussweep::app::Settings settings(KSharedConfig::openConfig(path));
        QVERIFY(settings.intervalMs() > 0);
        QVERIFY(settings.historySeconds() >= settings.minHistorySeconds() && settings.historySeconds() <= settings.maxHistorySeconds());
        QCOMPARE(settings.lockMinutes(), int(argussweep::app::Settings::kMaxLockMinutes));
        QVERIFY(settings.choices().at(argussweep::app::Settings::Temperature) < 3);
        QCOMPARE(settings.choices().at(argussweep::app::Settings::MemoryUnit), 0);
        QCOMPARE(settings.columnWidths().keys(), QStringList{u"all/name"_s});
        QVERIFY(settings.columns().isEmpty());
    }
    // Behind a hidden window the hardware is still read, so that no graph gets a hole; the lists of the open page are not.
    void aHiddenWindowReadsNoLists()
    {
        m_session->setTopics({u"processes"_s});
        m_source.settle(true);  // the look at the start is done
        QVERIFY(m_source.m_topics.contains(u"processes"_s) && m_source.m_topics.contains(u"cpu"_s));
        m_session->setWindowVisible(false);
        QVERIFY(!m_source.m_topics.contains(u"processes"_s));
        QVERIFY(m_source.m_topics.contains(u"cpu"_s) && m_source.m_topics.contains(u"network"_s));
        m_session->setTopics({u"services"_s});  // still hidden
        QVERIFY(!m_source.m_topics.contains(u"services"_s));
        m_session->setWindowVisible(true);
        QVERIFY(m_source.m_topics.contains(u"services"_s));
    }
    // At the start every part that a computer may lack is asked for once, so that the side list offers no empty pages.
    void whatThisComputerHasIsFoundOut()
    {
        QSignalSpy kinds(m_session.get(), &Session::kindsChanged);
        m_source.m_settled = false;
        m_session->setTopics({u"overview"_s});
        QVERIFY(m_source.m_topics.contains(u"gpu"_s) && m_source.m_topics.contains(u"sensors"_s));
        QCOMPARE(m_session->state(), Session::Connecting);
        // BlueZ was asked and has not answered: nothing may be decided yet.
        client::Device bluetooth{u"bluetooth:status"_s, u"bluetooth-status"_s, {}, {}, {{u"bluetooth.state"_s, client::ReadingStatus::Waiting, {}}}};
        const client::Device gpu{u"gpu:card0"_s, u"gpu"_s, {}, u"Graphics"_s, {}};
        m_source.report({gpu, bluetooth});
        m_source.settle(true);
        QVERIFY(kinds.isEmpty());
        QCOMPARE(m_session->state(), Session::Connecting);
        m_source.report({gpu, {u"bluetooth-adapter:hci0"_s, u"bluetooth-adapter"_s, {}, u"hci0"_s, {}}});
        QCOMPARE(kinds.size(), 1);
        QCOMPARE(m_session->kinds(), (QStringList{u"bluetooth-adapter"_s, u"gpu"_s}));
        QCOMPARE(m_session->state(), Session::Live);
        // From now on the sensors, which take long to read, are left out: this computer has none.
        QVERIFY(m_source.m_topics.contains(u"overview"_s) && m_source.m_topics.contains(u"gpu"_s) && !m_source.m_topics.contains(u"sensors"_s));
    }
    // The rule behind "nothing is drawn anew": a value that stays the same is not reported, and one that changes is
    // reported alone. A page that is built on these cannot flicker.
    void onlyWhatChangesIsReported()
    {
        const auto disk = [](const QString &id, double busy, double free) {
            return client::Device{id, u"disk"_s, {}, id, {reading(u"disk.busy"_s, busy), reading(u"volume.free"_s, free)}};
        };
        DeviceListModel devices;
        devices.setKinds({u"disk"_s});
        ReadingListModel readings;
        readings.setDeviceId(u"b"_s);
        DeviceRef first;
        first.setDevice(u"first:disk"_s);
        ReadingRef busy;
        busy.setDevice(u"b"_s);
        busy.setMetric(u"disk.busy"_s);
        ReadingRef free;
        free.setDevice(u"b"_s);
        free.setMetric(u"volume.free"_s);
        m_source.report({disk(u"a"_s, 1, 10), disk(u"b"_s, 2, 20), disk(u"c"_s, 3, 30)});

        const QSignalSpy resets(&devices, &QAbstractItemModel::modelReset), inserts(&devices, &QAbstractItemModel::rowsInserted),
            removes(&devices, &QAbstractItemModel::rowsRemoved), moves(&devices, &QAbstractItemModel::rowsMoved), readingResets(&readings, &QAbstractItemModel::modelReset),
            named(&first, &DeviceRef::changed), freeChanged(&free, &ReadingRef::changed);
        QSignalSpy rows(&devices, &QAbstractItemModel::dataChanged), values(&readings, &QAbstractItemModel::dataChanged), busyChanged(&busy, &ReadingRef::changed);
        m_source.report(m_source.m_devices);  // the same again
        QVERIFY(rows.isEmpty() && values.isEmpty() && busyChanged.isEmpty());
        m_source.report({disk(u"a"_s, 1, 10), disk(u"b"_s, 7, 20), disk(u"c"_s, 3, 30)});
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows[0][0].value<QModelIndex>().row(), 1);
        QCOMPARE(rows[0][1].value<QModelIndex>().row(), 1);
        QCOMPARE(values.size(), 1);
        QCOMPARE(values[0][0].value<QModelIndex>().row(), 0);
        QCOMPARE(values[0][1].value<QModelIndex>().row(), 0);
        QCOMPARE(busyChanged.size(), 1);
        QCOMPARE(busy.number(), 7.0);
        QVERIFY(freeChanged.isEmpty() && named.isEmpty());
        QVERIFY(resets.isEmpty() && inserts.isEmpty() && removes.isEmpty() && moves.isEmpty() && readingResets.isEmpty());
    }
    void aMissingValueIsNeverZero()
    {
        ReadingRef busy;
        QCOMPARE(busy.value(), u"—"_s);
        busy.setDevice(u"disk:x"_s);
        busy.setMetric(u"disk.busy"_s);
        QCOMPARE(busy.status(), int(client::ReadingStatus::Waiting));
        for (const auto status : {client::ReadingStatus::Waiting, client::ReadingStatus::NeedsAdmin, client::ReadingStatus::Unsupported, client::ReadingStatus::Failed}) {
            m_source.report({{u"disk:x"_s, u"disk"_s, {}, u"X"_s, {{u"disk.busy"_s, status, {}}}}});
            QVERIFY(!busy.known());
            QCOMPARE(busy.value(), u"—"_s);
            QVERIFY(qIsNaN(m_session->number(u"disk:x"_s, u"disk.busy"_s)));
            QVERIFY(m_session->text(u"disk:x"_s, u"disk.busy"_s).isEmpty());
        }
        m_source.report({{u"disk:x"_s, u"disk"_s, {}, u"X"_s, {reading(u"disk.busy"_s, 0.0)}}});
        QVERIFY(busy.known());  // a real 0 is a value
        m_source.report({});    // unplugged
        QVERIFY(!busy.known());
        QCOMPARE(busy.value(), u"—"_s);
    }
    void devicesAreFoundByWhatTheyAre()
    {
        const auto net = [](const QString &id, const QString &kind, const QString &state) {
            return client::Device{id, kind, {}, id, {reading(u"net.state"_s, state)}};
        };
        DeviceRef ref;
        ref.setDevice(u"first:net,net-virtual"_s);
        QVERIFY(ref.deviceId().isEmpty());
        m_source.report({net(u"net:vpn"_s, u"net-virtual"_s, u"Connected"_s), net(u"net:cable"_s, u"net"_s, u"Not connected"_s), net(u"net:wifi"_s, u"net"_s, u"Connected"_s)});
        QCOMPARE(ref.deviceId(), u"net:wifi"_s);
        ref.setDevice(u"net:cable"_s);
        QCOMPARE(ref.deviceId(), u"net:cable"_s);
        ref.setDevice(u"named:volume:/"_s);
        QVERIFY(ref.deviceId().isEmpty());
        m_source.report({{u"volume:1"_s, u"volume"_s, {}, u"/home"_s, {}}, {u"volume:2"_s, u"volume"_s, {}, u"/"_s, {}}});
        QCOMPARE(ref.deviceId(), u"volume:2"_s);
        for (const QString &nonsense : {u"named:"_s, u"named:volume"_s, u"first:"_s, u"first:,,"_s, u":"_s}) {
            ref.setDevice(nonsense);
            QVERIFY2(ref.deviceId().isEmpty(), qPrintable(nonsense));
        }
    }
    void aTableOfDevices()
    {
        m_source.m_catalogue = {{u"device.type"_s, {.id = u"device.type"_s, .label = u"Type"_s, .unit = u"text"_s, .access = {}, .section = u"internal"_s, .source = {}, .help = {}}},
                                {u"usb.serial"_s, {.id = u"usb.serial"_s, .label = u"Serial"_s, .unit = u"text"_s, .access = u"private"_s, .section = {}, .source = {}, .help = {}}}};
        const auto usb = [](const QString &name, const QString &type, double speed) {
            QList<client::Reading> all{reading(u"device.type"_s, type)};
            if (speed > 0)
                all.append(reading(u"usb.speed"_s, speed));
            all.append(reading(u"usb.serial"_s, u"SECRET-"_s + name));
            return client::Device{u"usb:"_s + name, u"usb"_s, {}, name, all};
        };
        DeviceListModel model;
        const QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setKinds({u"disk"_s, u"usb"_s});
        m_source.report({usb(u"mouse"_s, u"mouse"_s, 12), usb(u"stick"_s, u"storage"_s, 5000), usb(u"Hub"_s, u"hub"_s, 0), {u"disk:1"_s, u"disk"_s, {}, u"zz"_s, {}}, {u"cpu"_s, u"cpu"_s, {}, u"CPU"_s, {}}});
        QCOMPARE(names(model), (QStringList{u"zz"_s, u"mouse"_s, u"stick"_s, u"Hub"_s}));  // by kind, as asked
        // The main value is one for people, never the code that chooses the icon.
        QCOMPARE(model.index(1, 0).data(DeviceListModel::MainMetricRole).toString(), u"usb.speed"_s);
        QCOMPARE(model.index(1, 0).data(DeviceListModel::TypeRole).toString(), u"mouse"_s);
        // A serial number is shown by a click on it alone: it is in no list, and a search does not find it.
        QVERIFY(!model.index(1, 0).data(DeviceListModel::SummaryRole).toString().contains(u"SECRET"_s));
        QVERIFY(!model.index(1, 0).data(DeviceListModel::CellsRole).toMap().contains(u"usb.serial"_s));
        model.setSearch(u"secret"_s);
        QCOMPARE(model.count(), 0);
        model.setSearch(u" HUB "_s);
        QCOMPARE(names(model), QStringList{u"Hub"_s});
        model.setSearch({});
        model.setKinds({u"usb"_s});
        model.setSortMetric(u"name"_s);
        QCOMPARE(names(model), (QStringList{u"Hub"_s, u"mouse"_s, u"stick"_s}));
        model.setSortMetric(u"usb.speed"_s);
        QCOMPARE(names(model), (QStringList{u"mouse"_s, u"stick"_s, u"Hub"_s}));  // 12 before 5000: as numbers
        model.setDescending(true);
        QCOMPARE(names(model), (QStringList{u"stick"_s, u"mouse"_s, u"Hub"_s}));  // without a value: last either way
        model.setTypes({u"mouse"_s, u"hub"_s});
        QCOMPARE(names(model), (QStringList{u"mouse"_s, u"Hub"_s}));
        model.setExcludedTypes({u"hub"_s});
        QCOMPARE(names(model), QStringList{u"mouse"_s});
        QCOMPARE(model.rowOf(u"usb:mouse"_s), 0);
        QCOMPARE(model.rowOf(u"usb:none"_s), -1);
        QVERIFY(model.idAt(7).isEmpty());
        m_source.m_catalogue.clear();
    }
    // A new line in metrics.def appears on the pages with its section, without a change of the app.
    void readingsBySection()
    {
        const auto info = [](const QString &id, const QString &section) {
            return client::MetricInfo{.id = id, .label = id, .unit = u"count"_s, .access = {}, .section = section, .source = {}, .help = {}};
        };
        m_source.m_catalogue = {{u"a"_s, info(u"a"_s, u"use"_s)}, {u"b"_s, info(u"b"_s, u"use"_s)}, {u"c"_s, info(u"c"_s, u"hardware"_s)}, {u"d"_s, info(u"d"_s, u"internal"_s)}};
        m_source.report({{u"x"_s, u"gpu"_s, {}, u"X"_s, {reading(u"a"_s, 1.0), reading(u"b"_s, 2.0), reading(u"c"_s, 3.0), reading(u"d"_s, 4.0), reading(u"new"_s, 5.0)}},
                         {u"y"_s, u"gpu"_s, {}, u"Y"_s, {reading(u"c"_s, 9.0)}}});
        ReadingListModel model;
        const QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        const auto shown = [&] {
            QStringList out;
            for (int i = 0; i < model.rowCount(); ++i)
                out.append(model.index(i, 0).data(ReadingListModel::MetricRole).toString());
            return out;
        };
        model.setDeviceId(u"x"_s);
        QCOMPARE(shown(), (QStringList{u"a"_s, u"b"_s, u"c"_s, u"new"_s}));  // never the internal one
        model.setSections({u"use"_s});
        QCOMPARE(shown(), (QStringList{u"a"_s, u"b"_s}));
        model.setHidden({u"a"_s});
        QCOMPARE(shown(), QStringList{u"b"_s});
        model.setMetrics({u"y/c"_s, u"missing"_s});
        QCOMPARE(shown(), (QStringList{u"c"_s, u"missing"_s, u"b"_s}));
        QCOMPARE(model.index(0, 0).data(ReadingListModel::NumberRole).toDouble(), 9.0);
        QCOMPARE(model.index(1, 0).data(ReadingListModel::StatusRole).toInt(), int(client::ReadingStatus::Unsupported));
        model.setOnlyKnown(true);
        QCOMPARE(shown(), (QStringList{u"c"_s, u"b"_s}));
        m_source.m_catalogue.clear();
    }
    // "link.speed" and "link.speed.kind" are one line: what kind of connection, then how much it carries.
    void aSpeedIsWrittenWithItsKind()
    {
        const auto info = [](const QString &id, const QString &unit, const QString &section) {
            return client::MetricInfo{.id = id, .label = id, .unit = unit, .access = {}, .section = section, .source = {}, .help = {}};
        };
        m_source.m_catalogue = {{u"link.speed"_s, info(u"link.speed"_s, u"count"_s, u"configuration"_s)},
                                {u"link.speed.kind"_s, info(u"link.speed.kind"_s, u"text"_s, u"internal"_s)}};
        m_source.report({{u"x"_s, u"gpu"_s, {}, u"X"_s, {reading(u"link.speed"_s, 7.0), reading(u"link.speed.kind"_s, u"PCIe 4.0"_s)}}});
        ReadingListModel model;
        model.setDeviceId(u"x"_s);
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(model.index(0, 0).data(ReadingListModel::ValueRole).toString(), u"PCIe 4.0, 7"_s);
        // Without a kind the number stands alone.
        m_source.report({{u"x"_s, u"gpu"_s, {}, u"X"_s, {reading(u"link.speed"_s, 8.0)}}});
        QCOMPARE(model.index(0, 0).data(ReadingListModel::ValueRole).toString(), u"8"_s);
        m_source.m_catalogue.clear();
    }
    // The last line of a table adds up what can be added up, and says "All" where only the whole is known.
    // Counted, refused by Linux, and not counted at all are three different things.
    void whatProgramsReadFromMemory()
    {
        ProcessModel model;
        model.setGrouped(false);
        model.setSortColumn(ProcessModel::ByMemoryRead);
        auto fast = process(1, "fast", "", 0), idle = process(2, "idle", "", 0), other = process(3, "other", "", 0), unknown = process(4, "unknown", "", 0);
        fast.flags = idle.flags = client::MemoryReads;
        fast.memoryRead = 3.0 * 1024 * 1024;
        other.flags = client::MemoryReadsDenied;
        m_source.show({idle, other, unknown, fast});
        QHash<QString, QString> shown;
        for (int row = 0; row < model.rowCount(); ++row)
            shown.insert(model.index(row, 0).data(ProcessModel::NameRole).toString(), model.index(row, 0).data(ProcessModel::MemoryReadRole).toString());
        QCOMPARE(names(model).first(), u"fast"_s);
        QCOMPARE(shown[u"fast"_s], u"3.0 MiB/s"_s);
        QCOMPARE(shown[u"idle"_s], u"0 B/s"_s);
        QCOMPARE(shown[u"other"_s], ProcessModel::lockedText());
        QCOMPARE(shown[u"unknown"_s], u"—"_s);
        QCOMPARE(model.totals().value(u"memoryRead"_s).toMap().value(u"number"_s).toDouble(), fast.memoryRead);
    }
    void totalsOfATable()
    {
        ProcessModel model;
        auto a = process(1, "a", "", 2), b = process(2, "b", "", 3);
        a.threads = 4;
        b.threads = 5;
        m_source.report({{u"memory"_s, u"memory"_s, {}, u"Memory"_s, {reading(u"memory.used"_s, 4096.0)}}});
        m_source.show({a, b});
        const auto total = [&](const QString &column) { return model.totals().value(column).toMap(); };
        QCOMPARE(total(u"cpu"_s).value(u"number"_s).toDouble(), 5.0);
        QCOMPARE(total(u"threads"_s).value(u"number"_s).toDouble(), 9.0);
        QCOMPARE(total(u"memory"_s).value(u"number"_s).toDouble(), 4096.0);  // not 1024 + 2048: programs share memory
        QVERIFY(total(u"swap"_s).isEmpty());                                 // not known, so not said
        model.setSearch(u"b"_s);
        QCOMPARE(total(u"cpu"_s).value(u"number"_s).toDouble(), 3.0);
        const QSignalSpy changed(&model, &ProcessModel::totalsChanged);
        m_source.show(m_source.m_processes);
        QVERIFY(changed.isEmpty());
    }
    // Graphics figures of the whole computer: with one graphics device, its usage and both parts of its memory.
    void graphicsTotalsOfATable()
    {
        ProcessModel model;
        const client::Device card{u"gpu:card0"_s, u"gpu"_s, {}, u"Graphics"_s,
                                  {reading(u"gpu.usage"_s, 12.0), reading(u"gpu.vram.used"_s, 1024.0), reading(u"gpu.shared.used"_s, 2048.0)}};
        const auto total = [&](const QString &column) { return model.totals().value(column).toMap().value(u"number"_s); };
        m_source.report({card});
        m_source.show({process(1, "a", "", 2)});
        QCOMPARE(total(u"gpu"_s).toDouble(), 12.0);
        QCOMPARE(total(u"gpuMemory"_s).toDouble(), 3072.0);
        QCOMPARE(total(u"gpuReserved"_s).toDouble(), 1024.0);
        QCOMPARE(total(u"gpuShared"_s).toDouble(), 2048.0);
        // With two, neither speaks for the computer, until a table is about one of them.
        client::Device second = card;
        second.id = u"gpu:card1"_s;
        m_source.report({card, second});
        m_source.show({process(1, "a", "", 3)});
        QVERIFY(!total(u"gpu"_s).isValid());
        QVERIFY(!total(u"gpuMemory"_s).isValid());
    }
    // Icons of apps come from the menu entry and the user's icon theme, not from drawings of ours.
    void graphicsMemoryInItsTwoParts()
    {
        ProcessModel model;
        model.setGrouped(false);
        client::Process split = process(1, "split", "", 2), whole = process(2, "whole", "", 1);
        split.flags = whole.flags = client::UsesGpu;
        split.gpuMemory = 6 * 1024 * 1024;
        split.gpuReserved = 1024 * 1024;
        split.gpuShared = 5 * 1024 * 1024;
        split.gpuSplit = true;
        split.uses = {{u"gpu:card0"_s, 0, 1024 * 1024, 1}, {u"gpu-memory:card0"_s, 1024 * 1024, 0, 1},
                      {u"gpu:card1"_s, 0, 5 * 1024 * 1024, 1}, {u"gpu-memory:card1"_s, 4 * 1024 * 1024, 1024 * 1024, 1}};
        whole.gpuMemory = 2 * 1024 * 1024;  // as an older service says it: no parts
        whole.uses = {{u"gpu:card1"_s, 0, 2 * 1024 * 1024, 1}};
        m_source.show({split, whole});
        model.setSortColumn(ProcessModel::ByGpuShared);
        const auto cells = [&](int row) {
            return QStringList{model.index(row, 0).data(ProcessModel::GpuReservedRole).toString(),
                               model.index(row, 0).data(ProcessModel::GpuSharedRole).toString(),
                               model.index(row, 0).data(ProcessModel::GpuMemoryRole).toString()};
        };
        QCOMPARE(cells(0), (QStringList{u"1.0 MiB"_s, u"5.0 MiB"_s, u"6.0 MiB"_s}));
        QCOMPARE(cells(1), (QStringList{u"—"_s, u"—"_s, u"2.0 MiB"_s}));  // not known, which is not 0

        model.setDevice(u"gpu:card1"_s);  // of this card alone
        QCOMPARE(cells(0), (QStringList{u"4.0 MiB"_s, u"1.0 MiB"_s, u"5.0 MiB"_s}));
        QCOMPARE(cells(1), (QStringList{u"—"_s, u"—"_s, u"2.0 MiB"_s}));

        // The side panel says the same, and names the files on drives apart from everything that is open.
        split.openFiles = 7;
        m_source.show({split});
        ProcessInspector inspector;
        inspector.setActive(true);
        inspector.setProcess({{u"pid"_s, 1}, {u"start"_s, QString::number(split.key.start)}, {u"mine"_s, true}});
        const auto value = [&](QStringView metric) {
            for (int row = 0; row < inspector.rowCount(); ++row)
                if (inspector.index(row, 0).data(ProcessInspector::MetricRole).toString() == metric)
                    return inspector.index(row, 0).data(ProcessInspector::ValueRole).toString();
            return QString();
        };
        m_source.m_details = {};
        QCOMPARE(value(u"process.gpu.memory"), u"6.0 MiB"_s);
        QCOMPARE(value(u"process.gpu.reserved"), u"1.0 MiB"_s);
        QCOMPARE(value(u"process.gpu.shared"), u"5.0 MiB"_s);
        QCOMPARE(value(u"process.files_on_drives"), u"7"_s);
    }

    void appsHaveTheIconOfTheirMenuEntry()
    {
        ProcessModel model;
        m_source.show({process(1, "painted", "org.example.Painted", 1)});
        QCOMPARE(names(model), QStringList{u"Painted App"_s});
        QCOMPARE(model.index(0, 0).data(ProcessModel::IconRole).toString(), m_folder.filePath(u"icon.png"_s));
    }
    void protectedDetailsAreLockedAtFirst()
    {
        QVERIFY(!m_admin.unlocked());
        QCOMPARE(m_admin.secondsLeft(), 0);
        m_admin.lock();  // locked already: nothing to give back
        QVERIFY(!m_admin.unlocked());
    }
    // The panel reads at other moments than the table: what both show is taken from the table's list.
    void theSidePanelAgreesWithTheTable()
    {
        for (const auto &[id, unit] : std::initializer_list<std::pair<QString, QString>>{
                 {u"process.status.State"_s, u"text"_s}, {u"process.status.Threads"_s, u"count"_s}, {u"process.status.VmRSS"_s, u"bytes"_s}})
            m_source.m_catalogue.insert(id, {id, id, unit, {}, {}, {}, {}});
        m_source.m_details = {{u"process.status.State"_s, client::ReadingStatus::Ok, u"Running"_s},
                              {u"process.status.Threads"_s, client::ReadingStatus::Ok, 99.0},
                              {u"process.status.VmRSS"_s, client::ReadingStatus::Ok, 999e6}};
        const auto done = qScopeGuard([&] { m_source.m_details.clear(); });
        auto listed = process(7, "alone", "", 1);
        listed.state = u"S"_s;
        listed.threads = 3;
        listed.memory = 5 * 1024 * 1024;
        m_source.show({listed});

        ProcessInspector inspector;
        inspector.setActive(true);
        inspector.setProcess({{u"pid"_s, 7}, {u"start"_s, QString::number(listed.key.start)}, {u"mine"_s, true}});
        const auto value = [&](QStringView metric) {
            for (int row = 0; row < inspector.rowCount(); ++row)
                if (inspector.index(row, 0).data(ProcessInspector::MetricRole).toString() == metric)
                    return inspector.index(row, 0).data(ProcessInspector::ValueRole).toString();
            return QString();
        };
        QCOMPARE(value(u"process.status.State"), u"Sleeping"_s);
        QCOMPARE(value(u"process.status.Threads"), u"3"_s);
        QCOMPARE(value(u"process.status.VmRSS"), u"5.0 MiB"_s);

        listed.state = u"R"_s;
        listed.threads = 4;
        m_source.show({listed});  // the table has a new reading, the panel has not asked again
        QCOMPARE(value(u"process.status.State"), u"Running"_s);
        QCOMPARE(value(u"process.status.Threads"), u"4"_s);

        m_source.show({});  // it has ended: what was read last stays
        QCOMPARE(value(u"process.status.Threads"), u"4"_s);
    }
    // Linux keeps some of one's own processes from their owner, such as this app itself after "Unlock".
    void ownProtectedProcessIsAskedThroughTheHelper()
    {
        qDBusRegisterMetaType<QList<QStringList>>();
        FakeHelper helper;
        QDBusConnection bus = QDBusConnection::sessionBus();
        QVERIFY(bus.registerService(QString::fromLatin1(product::kHelperName)));
        QVERIFY(bus.registerVirtualObject(QString::fromLatin1(product::kHelperPath), &helper));
        m_session.reset();
        client::AdminAccess admin{bus};
        m_session = std::make_unique<Session>(m_source, admin, KSharedConfig::openConfig(m_folder.filePath(u"testrc"_s)));
        const auto done = qScopeGuard([&] {
            m_session.reset();  // before `admin` is gone
            bus.unregisterService(QString::fromLatin1(product::kHelperName));
            bus.unregisterObject(QString::fromLatin1(product::kHelperPath));
        });
        m_source.m_refusals.insert(7, client::SourceError::NeedsAdmin);
        ProcessInspector inspector;
        inspector.setList(u"files"_s);
        inspector.setActive(true);
        inspector.setProcess({{u"pid"_s, 7}, {u"start"_s, u"700"_s}, {u"mine"_s, true}});
        QVERIFY(inspector.needsAdmin());
        QCOMPARE(inspector.table()->rowCount(), 0);

        admin.unlock();
        QTRY_COMPARE(inspector.table()->rowCount(), 1);
        QVERIFY(!inspector.needsAdmin());
        inspector.setList({});  // the single values come from the helper too
        QTRY_VERIFY(helper.asked.contains(u"GetProcessDetails"_s));

        admin.lock();
        inspector.setList(u"files"_s);
        QTRY_VERIFY(inspector.needsAdmin());
        QCOMPARE(inspector.table()->rowCount(), 0);
    }
    // Only services of the signed-in user: those of the computer are asked for on the real system bus.
    void startStopAndRestartAskSystemd()
    {
        FakeSystemd systemd;
        QDBusConnection bus = QDBusConnection::sessionBus();
        // Fails on a desktop's own bus, where the real systemd has the name: then nothing is asked.
        QVERIFY(bus.registerService(u"org.freedesktop.systemd1"_s));
        QVERIFY(bus.registerObject(u"/org/freedesktop/systemd1"_s, &systemd, QDBusConnection::ExportAllSlots));
        ServiceActions &actions = *m_session->serviceActions();
        QSignalSpy messages(&actions, &ServiceActions::message);
        for (const QString &verb : {u"start"_s, u"stop"_s, u"restart"_s, u"continue"_s})
            actions.run(u"a.service"_s, u"user"_s, verb);
        actions.run(u"a.service"_s, u"user"_s, u"delete"_s);  // not one of the four: nothing happens
        actions.run({}, u"user"_s, u"stop"_s);
        QTRY_COMPARE(messages.size(), 4);
        QCOMPARE(systemd.calls, (QStringList{u"start a.service replace"_s, u"stop a.service replace"_s, u"restart a.service replace"_s, u"continue a.service -"_s}));
        QVERIFY(messages.first().first().toString().contains(u"a.service"_s));
        actions.run(u"refused.service"_s, u"user"_s, u"stop"_s);
        QTRY_COMPARE(messages.size(), 5);
        QVERIFY(messages.last().first().toString().contains(u"not allowed"_s));
        bus.unregisterService(u"org.freedesktop.systemd1"_s);
        bus.unregisterObject(u"/org/freedesktop/systemd1"_s);
    }
    void services()
    {
        const auto service = [](const char *name, const char *state, double memory) {
            const QString text = QString::fromUtf8(name);
            return client::Device{u"service:system:"_s + text, u"service"_s, u"system"_s, text,
                                  {{u"service.state"_s, client::ReadingStatus::Ok, QString::fromUtf8(state)},
                                   {u"service.memory"_s, memory < 0 ? client::ReadingStatus::Unsupported : client::ReadingStatus::Ok, memory}}};
        };
        ServiceModel model;
        const QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        m_source.m_devices = {service("b", "Running", 5), service("a", "Running", 9), service("c", "Stopped", -1), service("d", "Failed", -1)};
        Q_EMIT m_source.devicesChanged();
        QCOMPARE(names(model), (QStringList{u"a"_s, u"b"_s}));  // those that run, as the page opens
        QCOMPARE(model.runningCount(), 2);
        QCOMPARE(model.failedCount(), 1);
        QCOMPARE(model.allCount(), 4);
        m_source.m_devices.append(service("e.service", "Running", 1));
        Q_EMIT m_source.devicesChanged();
        QCOMPARE(names(model).last(), u"e.service"_s);
        QCOMPARE(model.index(2, 0).data(ServiceModel::TitleRole).toString(), u"e"_s);
        m_source.m_devices.removeLast();
        Q_EMIT m_source.devicesChanged();
        model.sortBy(ServiceModel::ByMemory);
        QCOMPARE(names(model).first(), u"a"_s);
        model.setShow(ServiceModel::Failed);
        QCOMPARE(names(model), QStringList{u"d"_s});
        QCOMPARE(model.runningCount(), 2);  // the numbers on the tabs do not depend on the tab
        m_source.m_devices.append(service("f", "Paused", 1));
        Q_EMIT m_source.devicesChanged();
        model.setShow(ServiceModel::Paused);
        QCOMPARE(names(model), QStringList{u"f"_s});
        QCOMPARE(model.runningCount(), 3);  // a paused one has processes
        model.setShow(ServiceModel::Everything);
        QCOMPARE(model.count(), 5);
    }
    void servicesWaitForTheFirstResult()
    {
        m_source.m_devices.clear();
        Q_EMIT m_source.devicesChanged();
        ServiceModel model;
        QVERIFY(model.loading());
        m_source.m_devices = {{u"service:status"_s, u"service-status"_s, {}, {},
                               {{u"service.state"_s, client::ReadingStatus::Waiting, {}}}}};
        Q_EMIT m_source.devicesChanged();
        QVERIFY(model.loading());
        QCOMPARE(model.count(), 0);
        m_source.m_devices.front().readings.front().status = client::ReadingStatus::Ok;
        Q_EMIT m_source.devicesChanged();
        QVERIFY(!model.loading());
        QCOMPARE(model.count(), 0);
        m_source.m_devices.clear();
    }
};
QTEST_MAIN(TestModels)
#include "test_models.moc"
