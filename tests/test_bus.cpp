// The real service and helper, talked to by the real client library, on a private bus.
#include "client/admin_access.h"
#include "client/dbus_source.h"
#include "product.h"

#include <QDBusConnectionInterface>
#include <QProcess>
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTest>

using namespace argussweep::client;
using namespace Qt::StringLiterals;

class TestBus : public QObject {
    Q_OBJECT
private:
    const QDBusConnection m_bus = QDBusConnection::sessionBus();
    QProcess m_service;

    void start(QProcess &process, const char *program, const char *name, const QStringList &arguments = {})
    {
        process.setProcessChannelMode(QProcess::ForwardedChannels);
        process.start(QString::fromUtf8(program), arguments);
        QTRY_VERIFY(m_bus.interface()->isServiceRegistered(QString::fromLatin1(name)).value());
    }
    static void stop(QProcess &process)
    {
        process.terminate();
        QVERIFY(process.waitForFinished(5000));
        QCOMPARE(process.exitStatus(), QProcess::NormalExit);
        QCOMPARE(process.exitCode(), 0);  // the sanitizers report memory errors and leaks through this
    }
    ProcessKey keyOf(DBusSource &source, qint64 pid)
    {
        for (const Process &p : source.processes())
            if (p.key.pid == pid)
                return p.key;
        return {};
    }
    template <typename T>
    std::expected<T, SourceError> wait(std::optional<std::expected<T, SourceError>> &answer)
    {
        [&] { QTRY_VERIFY(answer.has_value()); }();
        return answer.value_or(std::unexpected(SourceError::Failed));
    }

private Q_SLOTS:
    void initTestCase() { start(m_service, SERVICE_PROGRAM, argussweep::product::kServiceName); }
    void cleanupTestCase() { stop(m_service); }

    void everyTopic()
    {
        DBusSource source(m_bus);
        source.want({u"cpu"_s, u"memory"_s, u"gpu"_s, u"npu"_s, u"storage"_s, u"network"_s, u"sensors"_s, u"power"_s, u"usb"_s, u"media"_s, u"services"_s,
                     u"connected"_s, u"bluetooth"_s, u"health"_s, u"system"_s, u"kernel"_s, u"processes"_s}, 500);
        QTRY_COMPARE(source.state(), MonitorSource::State::Live);
        QTRY_VERIFY(!source.processes().isEmpty() && !source.catalogue().isEmpty());
        QTRY_VERIFY(std::ranges::any_of(source.devices(), [](const Device &d) {
            const Reading *usage = d.id == u"cpu" ? d.find(u"cpu.usage") : nullptr;
            return usage != nullptr && usage->status == ReadingStatus::Ok;
        }));
        for (const Device &device : source.devices())
            for (const Reading &reading : device.readings)
                QVERIFY2(source.catalogue().contains(reading.id), qPrintable(reading.id));
        QCOMPARE(source.catalogue().value(u"cpu.governor"_s).section, u"configuration"_s);
        QVERIFY(std::ranges::any_of(source.devices(), [](const Device &d) { return d.kind == u"linux"; }));
    }
    void changingTopicsDropsOldAnswers()
    {
        DBusSource source(m_bus);
        source.want({u"cpu"_s, u"memory"_s}, 500);
        source.want({u"memory"_s}, 500);
        QSignalSpy spy(&source, &MonitorSource::devicesChanged);
        QVERIFY(spy.wait());
        for (const Device &device : source.devices())
            QVERIFY(device.kind != u"cpu"_s);
    }
    // A change of page must not cause a reading right after the last one: speeds over a few milliseconds are far off.
    void changesDoNotCrowdReadings()
    {
        DBusSource source(QDBusConnection::sessionBus());
        QSignalSpy spy(&source, &MonitorSource::devicesChanged);
        source.want({u"cpu"_s}, 1000);
        QTRY_VERIFY_WITH_TIMEOUT(!spy.isEmpty(), 3000);
        const qsizetype before = spy.size();
        QElapsedTimer since;
        since.start();
        source.want({u"cpu"_s, u"kernel"_s}, 1000);
        QTRY_VERIFY_WITH_TIMEOUT(spy.size() > before, 3000);
        // The signal took a moment to arrive the first time, so a little less than the shortest interval.
        QVERIFY2(since.elapsed() >= 400, qPrintable(QString::number(since.elapsed())));
    }
    // A page must not say "nothing here" before the first answer about what it shows.
    void aNewTopicIsLoadingUntilItIsAnswered()
    {
        DBusSource source(m_bus);
        source.want({u"cpu"_s}, 500);
        QVERIFY(!source.settled());
        QTRY_VERIFY(source.settled());
        source.want({u"cpu"_s, u"usb"_s}, 500);
        QVERIFY(!source.settled());
        QTRY_VERIFY(source.settled());
        source.want({u"usb"_s}, 500);  // answered already: nothing to wait for
        QVERIFY(source.settled());
    }
    void wrongTopicIsRefused()
    {
        DBusSource source(m_bus);
        source.want({u"cpu"_s, u"nonsense"_s}, 500);
        QTRY_COMPARE(source.state(), MonitorSource::State::Unavailable);
    }
    void oneProcess()
    {
        QProcess child;
        child.start(u"sleep"_s, {u"30"_s});
        QVERIFY(child.waitForStarted());
        DBusSource source(m_bus);
        source.want({u"processes"_s}, 500);
        QTRY_VERIFY(keyOf(source, child.processId()).pid != 0);
        const ProcessKey key = keyOf(source, child.processId());

        std::optional<std::expected<QList<Reading>, SourceError>> details;
        source.details(this, key, [&](const auto &answer) { details = answer; });
        QVERIFY(wait(details)->size() > 50);

        std::optional<std::expected<TextTable, SourceError>> table;
        source.list(this, key, u"environment"_s, [&](const auto &answer) { table = answer; });
        QCOMPARE(wait(table)->columns.size(), 2);
        table.reset();
        source.list(this, key, u"../../etc/passwd"_s, [&](const auto &answer) { table = answer; });
        QVERIFY(!wait(table).has_value());

        std::optional<std::expected<bool, SourceError>> done;
        source.control(this, {key.pid, key.start + 1}, u"force-quit"_s, {}, [&](const auto &answer) { done = answer; });
        QCOMPARE(wait(done).error(), SourceError::Gone);
        done.reset();
        source.control(this, key, u"quit"_s, {}, [&](const auto &answer) { done = answer; });
        QVERIFY(wait(done).has_value());
        QTRY_COMPARE(child.state(), QProcess::NotRunning);
    }
    void comesBackAfterACrash()
    {
        DBusSource source(m_bus);
        source.want({u"cpu"_s}, 500);
        QTRY_COMPARE(source.state(), MonitorSource::State::Live);
        m_service.kill();
        QVERIFY(m_service.waitForFinished());
        QTRY_COMPARE(source.state(), MonitorSource::State::Unavailable);
        start(m_service, SERVICE_PROGRAM, argussweep::product::kServiceName);
        QTRY_COMPARE_WITH_TIMEOUT(source.state(), MonitorSource::State::Live, 10'000);
    }
    // The rule of the whole project: no app, no process.
    void endsSoonAfterTheLastClientLeft()
    {
        stop(m_service);
        start(m_service, SERVICE_PROGRAM, argussweep::product::kServiceName);
        for (const char *name : {"first", "second"}) {
            auto client = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QString::fromLatin1(name));
            auto call = QDBusMessage::createMethodCall(QString::fromLatin1(argussweep::product::kServiceName), QString::fromLatin1(argussweep::product::kServicePath),
                                                       QString::fromLatin1(argussweep::product::kServiceName), u"Subscribe"_s);
            call << 500U << QStringList{u"cpu"_s};
            QCOMPARE(client.call(call).type(), QDBusMessage::ReplyMessage);
        }
        QDBusConnection::disconnectFromBus(u"first"_s);
        QVERIFY(!m_service.waitForFinished(3000));  // the second one still looks
        QElapsedTimer since;
        since.start();
        QDBusConnection::disconnectFromBus(u"second"_s);
        QVERIFY(m_service.waitForFinished(5000));
        QCOMPARE(m_service.exitCode(), 0);
        QVERIFY(since.elapsed() < 4000);
        start(m_service, SERVICE_PROGRAM, argussweep::product::kServiceName);
    }
    void administrator_data()
    {
        QTest::addColumn<QString>("person");
        QTest::addColumn<bool>("allowed");
        QTest::newRow("allow") << u"allow"_s << true;
        QTest::newRow("deny") << u"deny"_s << false;
        QTest::newRow("cancel") << u"cancel"_s << false;
    }
    void administrator()
    {
        QFETCH(QString, person);
        QFETCH(bool, allowed);
        QProcess helper;
        start(helper, HELPER_PROGRAM, argussweep::product::kHelperName, {person});
        AdminAccess admin(m_bus);
        QSignalSpy refused(&admin, &AdminAccess::refused);
        admin.unlock();
        QVERIFY(admin.asking());
        QTRY_VERIFY(!admin.asking());
        QCOMPARE(admin.unlocked(), allowed);
        QCOMPARE(refused.count(), person == u"deny"_s ? 1 : 0);  // who cancels knows it

        // The hardware readings need no password; everything about other programs does.
        std::optional<std::expected<QList<Device>, SourceError>> hardware;
        admin.hardware(this, [&](const auto &answer) { hardware = answer; });
        QVERIFY(wait(hardware).has_value());
        // Asking the helper directly, without unlock(), must not get around the question.
        std::optional<std::expected<QList<Process>, SourceError>> processes;
        admin.processes(this, false, [&](const auto &answer) { processes = answer; });
        const auto all = wait(processes);
        QCOMPARE(all.has_value(), allowed);
        if (allowed)
            QVERIFY(std::ranges::any_of(*all, [](const Process &p) { return p.key.pid == quint32(QCoreApplication::applicationPid()); }));
        // The same list with what each program reads from memory is behind the same question.
        processes.reset();
        admin.processes(this, true, [&](const auto &answer) { processes = answer; });
        QCOMPARE(wait(processes).has_value(), allowed);
        // The kinds of kernel memory need the password too. /proc/slabinfo is readable by root only, so a person who
        // says yes gets past the password and then a reading error here, not the list; what counts is not refused.
        std::optional<std::expected<QList<Device>, SourceError>> kernel;
        admin.kernelMemory(this, [&](const auto &answer) { kernel = answer; });
        const auto kernelAnswer = wait(kernel);
        if (allowed)
            QVERIFY(kernelAnswer.has_value() || kernelAnswer.error() == SourceError::Failed);
        else
            QVERIFY(!kernelAnswer.has_value());
        std::optional<std::expected<bool, SourceError>> done;
        admin.control(this, {1, 0}, u"quit"_s, {}, [&](const auto &answer) { done = answer; });
        const SourceError why = wait(done).error();
        QCOMPARE(why, allowed ? SourceError::Refused : person == u"cancel"_s ? SourceError::Cancelled : SourceError::NeedsAdmin);
        admin.lock();
        QVERIFY(!admin.unlocked());
        stop(helper);
    }
    void withoutHelper()
    {
        AdminAccess admin(m_bus);
        QSignalSpy missing(&admin, &AdminAccess::helperMissing), refused(&admin, &AdminAccess::refused);
        admin.unlock();
        QTRY_COMPARE(missing.count(), 1);  // the app explains what to install
        QCOMPARE(refused.count(), 0);
        QVERIFY(!admin.unlocked());
    }
};
QTEST_GUILESS_MAIN(TestBus)
#include "test_bus.moc"
