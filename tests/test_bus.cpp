// The real service and helper, talked to by the real client library, on a private bus.
#include "client/admin_access.h"
#include "client/dbus_source.h"
#include "product.h"

#include <QDBusConnectionInterface>
#include <QProcess>
#include <QElapsedTimer>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <unistd.h>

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
    // One run of argussweepctl, to its end.
    struct Run {
        int code = -1;
        QString out, err;
    };
    static Run ctl(const QStringList &arguments, const QProcessEnvironment &environment = QProcessEnvironment::systemEnvironment(),
                   const QString &outputFile = {})
    {
        QProcess process;
        process.setProcessEnvironment(environment);
        if (!outputFile.isEmpty())
            process.setStandardOutputFile(outputFile);
        process.start(QString::fromUtf8(CTL_PROGRAM), arguments);
        if (!process.waitForFinished(30'000))
            return {};
        return {process.exitCode(), outputFile.isEmpty() ? QString::fromUtf8(process.readAllStandardOutput()) : QString(),
                QString::fromUtf8(process.readAllStandardError())};
    }

private Q_SLOTS:
    void initTestCase()
    {
        // The programs this test starts, whose messages it compares: without a UTF-8 locale, as in a bare container, Qt
        // writes a warning of its own first.
        qputenv("LC_ALL", "C.UTF-8");
        start(m_service, SERVICE_PROGRAM, argussweep::product::kServiceName);
    }
    void cleanupTestCase() { stop(m_service); }

    // It asks for a device topic beside the processes: the two answers of one reading must not count as two readings.
    void topWaitsForTheSecondReading()
    {
        stop(m_service);
        start(m_service, SERVICE_PROGRAM, argussweep::product::kServiceName);  // one that has read nothing yet
        QProcess ctl;
        ctl.start(QString::fromUtf8(CTL_PROGRAM), {u"top"_s});
        QVERIFY(ctl.waitForFinished(20'000));
        QCOMPARE(ctl.exitCode(), 0);
        const QStringList lines = QString::fromUtf8(ctl.readAllStandardOutput()).split(u'\n', Qt::SkipEmptyParts);
        QVERIFY(lines.size() > 2);
        // A dash stands where a process has no second reading: not in every row.
        QVERIFY(std::ranges::any_of(lines.mid(2), [](const QString &row) { return row.mid(7, 7).trimmed() != u"-"; }));
    }
    // Linux hides the graphics use of other users' processes with their connections: it is not 0.
    void topSaysNothingOfHiddenGraphics()
    {
        QHash<QString, uint> flags;
        for (const QString &line : ctl({u"top"_s, u"--raw"_s}).out.split(u'\n', Qt::SkipEmptyParts).mid(1))
            flags.insert(line.section(u'\t', 0, 0), line.section(u'\t', 11, 11).toUInt());
        int hidden = 0;
        for (const QString &row : ctl({u"top"_s}).out.split(u'\n', Qt::SkipEmptyParts).mid(2)) {
            const QStringList cells = row.split(u' ', Qt::SkipEmptyParts);
            if ((flags.value(cells.value(0)) & DevicesDenied) == 0)
                continue;
            ++hidden;
            QVERIFY2(cells.value(2) == u"admin", qPrintable(row));
        }
        if (hidden == 0)
            QSKIP("no process of another user among the busiest here");
    }
    // With long figures, as kibibits are, a column must grow: two values written together cannot be read.
    void topKeepsItsColumnsApart()
    {
        QTemporaryDir config;
        const QString name = QString::fromLatin1(argussweep::product::kConfigName);
        QFile file(config.filePath(name.isEmpty() ? u"argussweeprc"_s : name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[General]\nMemorySize=1\nMemoryUnit=2\n");
        file.close();
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert(u"XDG_CONFIG_HOME"_s, config.path());
        const Run run = ctl({u"top"_s}, environment);
        QCOMPARE(run.code, 0);
        const QStringList lines = run.out.split(u'\n', Qt::SkipEmptyParts);
        QVERIFY(lines.size() > 2 && run.out.contains(u"kbit"_s));
        const qsizetype name_at = lines.at(1).indexOf(u"NAME (APP)"_s);
        const QRegularExpression together(u"(bit|/s|%|admin)[-0-9a]"_s);
        for (const QString &row : lines.mid(2)) {
            QVERIFY2(!row.left(name_at).contains(together), qPrintable(row));
            QVERIFY2(row.mid(name_at - 2, 2) == u"  " && row.at(name_at) != u' ', qPrintable(lines.at(1) + u'\n' + row));
        }
    }
    // Each line of the details and of the devices: a name that stands alone, then a value.
    void everyReadingHasANameAndAValue()
    {
        QStringList known;
        for (const QString &line : ctl({u"metrics"_s}).out.split(u'\n', Qt::SkipEmptyParts))
            known.append(line.section(u' ', 0, 0));
        QVERIFY(known.size() > 100);
        const Run details = ctl({u"process"_s, QString::number(QCoreApplication::applicationPid())});
        const Run devices = ctl({u"devices"_s, u"cpu"_s, u"memory"_s, u"storage"_s, u"services"_s, u"system"_s, u"kernel"_s});
        for (const Run &run : {details, devices}) {
            QCOMPARE(run.code, 0);
            for (const QString &line : run.out.split(u'\n', Qt::SkipEmptyParts)) {
                if (!line.startsWith(u"    "))
                    continue;  // the line that names a device
                const QString words = line.mid(4);
                QVERIFY2(known.contains(words.section(u' ', 0, 0)), qPrintable(line));
                QVERIFY2(!words.section(u' ', 1).trimmed().isEmpty(), qPrintable(line));
            }
        }
    }
    // Nothing at all looks like a fault of the command.
    void aTopicWithoutHardwareSaysSo()
    {
        for (const char *topic : {"power", "usb", "media", "npu", "bluetooth", "connected"}) {
            const Run run = ctl({u"devices"_s, QString::fromLatin1(topic)});
            QCOMPARE(run.code, 0);
            QVERIFY2(!run.out.isEmpty() || run.err.contains(u"no such device"_s), topic);
        }
    }
    void aListThatCannotBeGivenSaysWhy()
    {
        const Run wrong = ctl({u"process"_s, QString::number(QCoreApplication::applicationPid()), u"nonsense"_s});
        QCOMPARE(wrong.code, 1);
        QVERIFY2(wrong.err.contains(u"There is no list \"nonsense\""_s) && wrong.err.contains(u"threads"_s), qPrintable(wrong.err));

        DBusSource source(m_bus);
        source.want({u"processes"_s}, 500);
        QTRY_VERIFY(!source.processes().isEmpty());
        const auto other = std::ranges::find_if(source.processes(), [](const Process &p) { return p.user != ::geteuid() && (p.flags & DevicesDenied) != 0; });
        if (other == source.processes().cend())
            QSKIP("no process of another user here");
        const Run denied = ctl({u"process"_s, QString::number(other->key.pid), u"files"_s});
        QCOMPARE(denied.code, 1);
        QVERIFY2(denied.err.contains(u"administrator"_s), qPrintable(denied.err));
    }
    // Still done, as scripts may rely on it, but not in silence.
    void whatIsNotUsedIsSaid()
    {
        const Run extra = ctl({u"top"_s, u"extra"_s});
        QCOMPARE(extra.code, 0);
        QVERIFY2(extra.err.contains(u"\"extra\""_s), qPrintable(extra.err));
        const Run raw = ctl({u"metrics"_s, u"--raw"_s});
        QCOMPARE(raw.code, 0);
        QVERIFY2(raw.err.contains(u"--raw"_s), qPrintable(raw.err));
        const Run unknown = ctl({u"nonsense"_s});
        QCOMPARE(unknown.code, 1);
        QVERIFY2(unknown.err.contains(u"There is no command \"nonsense\""_s), qPrintable(unknown.err));
        QCOMPARE(ctl({u"process"_s, QString::number(QCoreApplication::applicationPid())}).err, QString());
    }
    // A full disk: a script must not take a cut answer for a whole one.
    void outputThatCannotBeWrittenFails()
    {
        for (const QStringList &arguments : {QStringList{u"metrics"_s}, {u"devices"_s, u"cpu"_s}, {u"top"_s}, {u"diagnostics"_s}}) {
            const Run run = ctl(arguments, QProcessEnvironment::systemEnvironment(), u"/dev/full"_s);
            QVERIFY2(run.code == 1 && run.err.contains(u"Could not write"_s), qPrintable(arguments.join(u' ') + u": "_s + run.err));
        }
    }
    void diagnosticsWithoutAServiceSpeaksPlainly()
    {
        auto nowhere = QProcessEnvironment::systemEnvironment();
        nowhere.insert(u"DBUS_SESSION_BUS_ADDRESS"_s, u"unix:path=/nonexistent"_s);
        stop(m_service);
        const Run stopped = ctl({u"diagnostics"_s}), noBus = ctl({u"diagnostics"_s}, nowhere);
        start(m_service, SERVICE_PROGRAM, argussweep::product::kServiceName);
        for (const Run &run : {stopped, noBus}) {
            QCOMPARE(run.code, 1);
            QCOMPARE(run.err, u"No answer from the monitor service.\n"_s);
        }
    }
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
