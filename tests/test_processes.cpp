// The process table, details, lists and actions, on real processes started for the test.
#include <format>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include "core/process/control.h"
#include "core/process/details.h"
#include "core/process/lists.h"
#include "core/base/file.h"
#include "core/process/table.h"
#include "tests/fixture.h"

#include <QNetworkInterface>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <sys/resource.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

using namespace argussweep;
namespace {

const std::string kProc = "/proc";

// The key of a running process, with its real start time.
ProcessKey keyOf(qint64 pid)
{
    ProcessTable table(SystemPaths{}, 1);
    for (const ProcessSample &sample : table.scan(1))
        if (sample.key.pid == pid)
            return sample.key;
    return {};
}

// One process of a scan; nullptr when it is not in it.
const ProcessSample *findSample(const std::vector<ProcessSample> &samples, qint64 pid)
{
    const auto found = std::ranges::find_if(samples, [pid](const ProcessSample &s) { return s.key.pid == pid; });
    return found == samples.end() ? nullptr : &*found;
}

// A line as in /proc/PID/stat.
QByteArray statLine(int pid, const char *name, int ticks, int start)
{
    return QByteArray::number(pid) + " (" + name + ") S 1 1 1 0 -1 0 0 0 0 0 " + QByteArray::number(ticks) + " 0 0 0 20 0 1 0 "
           + QByteArray::number(start) + " 0 10 0 0 0 0 0 0 0 0 0 0 0 0 0 17 0 0 0 0 0 0\n";
}

}  // namespace

class TestProcesses : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void reusedNumberIsANewProcess()
    {
        const Fixture f;
        f.write("proc/50/stat", statLine(50, "old", 1000, 5));
        ProcessTable table(f.paths, 1);
        QVERIFY(table.scan(1)[0].flags & kFlagWaiting);
        f.write("proc/50/stat", statLine(50, "old", 1050, 5));
        QCOMPARE(table.scan(2)[0].cpuPercent, 50.0 * 100 / double(sysconf(_SC_CLK_TCK)));
        f.write("proc/50/stat", statLine(50, "new", 9000, 777));
        const auto &samples = table.scan(3);
        QVERIFY(samples[0].flags & kFlagWaiting);  // no rate made from two different processes
        QCOMPARE(samples[0].cpuPercent, 0.0);
        QCOMPARE(samples[0].name, std::string("new"));
        QCOMPARE(ProcessHandle::open(f.paths.proc, {50, 5}).error(), ProcessError::Gone);
        QVERIFY(ProcessHandle::open(f.paths.proc, {50, 777}).has_value());
    }
    void graphicsUse()
    {
        const Fixture f;
        const auto stat = [&](const char *gfx, const char *video) {
            const QByteArray text = QByteArray("drm-client-id:\t7\ndrm-engine-gfx:\t") + gfx + " ns\ndrm-engine-capacity-gfx:\t2\ndrm-engine-dec:\t" + video + " ns\n";
            f.write("proc/60/fdinfo/5", text);
            f.write("proc/60/fdinfo/6", text);  // the same client a second time
        };
        f.write("proc/60/stat", statLine(60, "game", 0, 5));
        QDir().mkpath(f.folder.filePath(QStringLiteral("proc/60/fd")));
        QVERIFY(QFile::link(QStringLiteral("/dev/dri/renderD128"), f.folder.filePath(QStringLiteral("proc/60/fd/5"))));
        QVERIFY(QFile::link(QStringLiteral("/dev/dri/renderD128"), f.folder.filePath(QStringLiteral("proc/60/fd/6"))));
        stat("0", "0");
        // The "render" door and the "card" door lead to the same device.
        f.write("sys/class/drm/renderD128/device/drm/card0/dev", "226:0\n");
        ProcessTable table(f.paths, 1);
        (void)table.scan(1);
        stat("300000000", "100000000");
        const auto &samples = table.scan(2);
        QVERIFY(samples[0].flags & kFlagUsesGpu);
        QCOMPARE(samples[0].gpuPercent, 30.0);
        QCOMPARE(samples[0].uses.size(), size_t(1));
        QCOMPARE(samples[0].uses[0].device, std::string("gpu:card0"));
        QCOMPARE(samples[0].uses[0].first, 30.0);
    }
    void networkUse()
    {
        const Fixture f;
        f.write("proc/70/stat", statLine(70, "browser", 0, 5));
        f.write("proc/71/stat", statLine(71, "helper", 0, 5));
        QDir().mkpath(f.folder.filePath(QStringLiteral("proc/70/fd")));
        QDir().mkpath(f.folder.filePath(QStringLiteral("proc/71/fd")));
        QVERIFY(QFile::link(QStringLiteral("socket:[900]"), f.folder.filePath(QStringLiteral("proc/70/fd/4"))));
        QVERIFY(QFile::link(QStringLiteral("socket:[900]"), f.folder.filePath(QStringLiteral("proc/71/fd/4"))));
        auto sockets = std::make_shared<std::vector<SocketSample>>();
        *sockets = {{900, 1000, 500, true, "eth0"}};
        ProcessTable table(f.paths, 1, [sockets] { return *sockets; });
        const auto total = [](const std::vector<ProcessSample> &all) {
            ProcessSample sum;
            for (const ProcessSample &s : all) {
                sum.connections += s.connections;
                sum.receiveRate += s.receiveRate;
                sum.sendRate += s.sendRate;
            }
            return sum;
        };
        const auto first = total(table.scan(1));
        QCOMPARE(first.connections, 1U);
        QCOMPARE(first.receiveRate, 0.0);  // one reading cannot give a speed
        (*sockets)[0] = {900, 4000, 1500, true, "eth0"};
        const auto &again = table.scan(3);
        const auto user = std::ranges::find_if(again, [](const ProcessSample &s) { return !s.uses.empty(); });
        QVERIFY(user != again.end());
        QCOMPARE(user->uses[0].device, std::string("net:eth0"));
        QCOMPARE(user->uses[0].first, 1500.0);
        QCOMPARE(user->uses[0].second, 500.0);
        QCOMPARE(user->uses[0].count, 1U);
        const auto second = total(again);
        QCOMPARE(second.receiveRate, 1500.0);
        QCOMPARE(second.sendRate, 500.0);
        // A connection opened since the last reading counts from zero.
        QVERIFY(QFile::link(QStringLiteral("socket:[901]"), f.folder.filePath(QStringLiteral("proc/70/fd/5"))));
        QVERIFY(QFile::link(QStringLiteral("socket:[901]"), f.folder.filePath(QStringLiteral("proc/71/fd/5"))));
        sockets->push_back({901, 800, 0, false, {}});  // on no adapter that is known
        const auto &third = table.scan(4);
        QCOMPARE(total(third).receiveRate, 800.0);
        QCOMPARE(total(third).connections, 1U);  // 901 has nobody at the other end
        QVERIFY(std::ranges::any_of(third, [](const ProcessSample &s) { return s.flags & kFlagUsesNetwork; }));
    }
    // The programs must add up to what the adapter counts: headers and answers without data belong to it.
    void packetsHaveHeaders()
    {
        QCOMPARE(bytesOnAdapter(1448, 1, false, true, true), 1514ULL);  // a full packet on Ethernet
        QCOMPARE(bytesOnAdapter(1428, 1, true, true, true), 1514ULL);
        QCOMPARE(bytesOnAdapter(0, 3, false, false, false), 120ULL);    // answers without data, through a VPN
    }
    // Linux adds the drive use of an ended process to the one that started it. That was shown once already.
    void endedProcessesAreNotCountedTwice()
    {
        const Fixture f;
        const auto process = [&](int pid, int parent, int written) {
            f.write(std::format("proc/{}/stat", pid).c_str(), statLine(pid, "x", 0, 5).replace(") S 1 ", ") S " + QByteArray::number(parent) + ' '));
            f.write(std::format("proc/{}/io", pid).c_str(), "read_bytes: 0\nwrite_bytes: " + QByteArray::number(written) + "\n");
        };
        const auto end = [&](int pid) { return QDir(f.folder.filePath(QStringLiteral("proc/%1").arg(pid))).removeRecursively(); };
        process(100, 1, 1000);
        process(101, 100, 0);
        process(102, 101, 0);
        ProcessTable table(f.paths, 1, [] { return std::vector<SocketSample>{}; });
        const auto shellWrites = [&](double now) { return findSample(table.scan(now), 100)->writeRate; };
        QCOMPARE(shellWrites(1), 0.0);
        process(101, 100, 5000);
        process(102, 101, 7000);
        QCOMPARE(shellWrites(2), 0.0);
        QVERIFY(end(101) && end(102));
        process(100, 1, 1000 + 5000 + 7000 + 300);  // both ended, and it wrote 300 itself
        QCOMPARE(shellWrites(3), 300.0);
        process(100, 1, 13'800);
        QCOMPARE(shellWrites(4), 500.0);
        QCOMPARE(table.last()[0].writtenBytes, 13'800ULL);  // the total stays as Linux gives it
    }
    void processorsWhoseCountersAreKnown()
    {
        const auto text = [](const char *vendor, int family, int model) {
            return std::format("processor\t: 0\nvendor_id\t: {}\ncpu family\t: {}\nmodel\t\t: {}\nmodel name\t: Some 99\n", vendor, family, model);
        };
        QVERIFY(memoryEvents(text("AuthenticAMD", 25, 117)).has_value());
        QVERIFY(!memoryEvents(text("AuthenticAMD", 25, 33)).has_value());   // Zen 3: never compared
        QVERIFY(!memoryEvents(text("GenuineIntel", 6, 183)).has_value());
        QVERIFY(!memoryEvents("").has_value());
    }
    // A known amount of data, on the real processor: every byte read from RAM is counted, none twice.
    void memoryReadsAreExact()
    {
        const auto cpuinfo = readFile("/proc/cpuinfo", 1024 * 1024);
        const auto events = memoryEvents(cpuinfo ? *cpuinfo : std::string());
        if (!events)
            QSKIP("the counters of this processor are not known");
        std::vector<std::uint64_t> data((128U << 20U) / sizeof(std::uint64_t), 1);
        auto reads = MemoryReads::open("/proc/self/task", *events, 1000);
        if (!reads)
            QSKIP("Linux does not let a user count here");
        std::uint64_t sum = 0;
        // Half of it in a thread that starts later: it belongs to the same counters.
        const auto pass = [&] { for (const std::uint64_t word : data) sum += word; };
        const std::uint64_t before = reads->bytes();
        pass();
        std::thread(pass).join();
        const double counted = double(reads->bytes() - before), real = 2.0 * double(data.size() * sizeof(std::uint64_t));
        QCOMPARE(sum, 2 * data.size());
        QVERIFY2(counted > real * 0.8 && counted < real * 1.3, qPrintable(QStringLiteral("counted %1 of %2 bytes").arg(counted).arg(real)));
        QCOMPARE(MemoryReads::open("/proc/self/task", *events, 0).error(), CountError::Unsupported);  // no room for more files
        QCOMPARE(MemoryReads::open("/proc/0/task", *events, 1000).error(), CountError::Ended);
    }
    void openFilesPerVolume()
    {
        const Fixture f;
        const QString real = QCoreApplication::applicationFilePath();  // a file that surely is on a real drive
        struct stat volume {};
        QCOMPARE(::stat(QFile::encodeName(real).constData(), &volume), 0);
        if (major(volume.st_dev) == 0)
            QSKIP("the tests are on a file system without a drive");
        f.write("proc/90/stat", statLine(90, "copier", 0, 5));
        QDir().mkpath(f.folder.filePath(QStringLiteral("proc/90/fd")));
        for (const int number : {3, 4})
            QVERIFY(QFile::link(real, f.folder.filePath(QStringLiteral("proc/90/fd/%1").arg(number))));
        QVERIFY(QFile::link(QStringLiteral("/dev/null"), f.folder.filePath(QStringLiteral("proc/90/fd/5"))));
        QVERIFY(QFile::link(QStringLiteral("pipe:[7]"), f.folder.filePath(QStringLiteral("proc/90/fd/6"))));
        ProcessTable table(f.paths, 1, [] { return std::vector<SocketSample>{}; });
        const auto &samples = table.scan(1);
        QCOMPARE(samples[0].uses.size(), size_t(1));
        QCOMPARE(samples[0].uses[0].device, std::format("volume:{}:{}", major(volume.st_dev), minor(volume.st_dev)));
        QCOMPARE(samples[0].uses[0].count, 2U);
    }
    void totalsSwapAndGraphicsMemory()
    {
        const Fixture f;
        f.write("proc/80/stat", statLine(80, "editor", 0, 5));
        f.write("proc/80/status", "Uid:\t1000\t33\t33\t33\nVmSwap:\t     2048 kB\n");
        f.write("proc/80/io", "read_bytes: 4096\nwrite_bytes: 8192\ncancelled_write_bytes: 0\n");
        f.write("proc/80/fdinfo/5", "drm-client-id:\t3\ndrm-memory-vram:\t999 KiB\ndrm-resident-vram:\t2 MiB\ndrm-resident-gtt:\t100 KiB\n");
        QDir().mkpath(f.folder.filePath(QStringLiteral("proc/80/fd")));
        QVERIFY(QFile::link(QStringLiteral("/dev/dri/renderD128"), f.folder.filePath(QStringLiteral("proc/80/fd/5"))));
        ProcessTable table(f.paths, 1, [] { return std::vector<SocketSample>{}; });
        const auto &samples = table.scan(1);
        QCOMPARE(samples[0].user, 33U);  // the rights it runs with, not who started it
        QCOMPARE(samples[0].swapBytes, 2048ULL * 1024);
        QCOMPARE(samples[0].readBytes, 4096ULL);
        QCOMPARE(samples[0].writtenBytes, 8192ULL);
        QCOMPARE(samples[0].gpuMemoryBytes, 2ULL * 1024 * 1024 + 100 * 1024);
        // The two parts, beside the card's own entry: set aside for graphics, and borrowed from RAM.
        const auto parts = std::ranges::find_if(samples[0].uses, [](const DeviceUse &use) { return use.device.starts_with("gpu-memory:"); });
        QVERIFY(parts != samples[0].uses.end());
        QCOMPARE(parts->first, 2.0 * 1024 * 1024);
        QCOMPARE(parts->second, 100.0 * 1024);
    }
    void connectionsInsideThisComputerAreLeftOut()
    {
        // 127.0.0.1, and this computer's own network address if it has one: neither passes an adapter.
        QList<QHostAddress> addresses{QHostAddress(QHostAddress::LocalHost)};
        for (const QHostAddress &address : QNetworkInterface::allAddresses())
            if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback()) {
                addresses.append(address);
                break;
            }
        for (const QHostAddress &address : std::as_const(addresses)) {
            QTcpServer server;
            QVERIFY(server.listen(address));
            QTcpSocket client;
            client.connectToHost(address, server.serverPort());
            QVERIFY(client.waitForConnected(1000));
            QVERIFY(server.waitForNewConnection(1000));
            const auto sockets = readSockets();
            const std::unique_ptr<QTcpSocket> accepted(server.nextPendingConnection());
            for (const qintptr descriptor : {client.socketDescriptor(), accepted->socketDescriptor()}) {
                struct stat info {};
                QCOMPARE(fstat(int(descriptor), &info), 0);
                QVERIFY2(!std::ranges::contains(sockets, std::uint64_t(info.st_ino), &SocketSample::id), qPrintable(address.toString()));
            }
        }
    }
    void namesLeaveOutArguments()
    {
        const Fixture f;
        const auto name = [&](const char *shortName, const QByteArray &commandLine) {
            f.write("proc/90/stat", statLine(90, shortName, 0, 5));
            f.write("proc/90/cmdline", commandLine);
            ProcessTable table(f.paths, 1, [] { return std::vector<SocketSample>{}; });
            return QString::fromStdString(table.scan(1)[0].name);
        };
        QCOMPARE(name("chrome", "/opt/chrome/chrome --type=renderer --dir=/tmp/x"), QStringLiteral("chrome"));
        QCOMPARE(name("example-sync-se", QByteArrayLiteral("/usr/bin/example-sync-service\0--quiet")), QStringLiteral("example-sync-service"));
        QCOMPARE(name("My Program", "/opt/My Program"), QStringLiteral("My Program"));
        // A script: the name is behind the program that runs it, but only a name that was cut off is looked up there.
        QCOMPARE(name("example-sync-se", QByteArrayLiteral("/usr/bin/python3\0-I\0/usr/libexec/example-sync-service")), QStringLiteral("example-sync-service"));
        QCOMPARE(name("python3", QByteArrayLiteral("/usr/bin/python3\0/srv/python3-tool.py")), QStringLiteral("python3"));
        QCOMPARE(name("exactly-fifteen", QByteArrayLiteral("/usr/bin/exactly-fifteen\0")), QStringLiteral("exactly-fifteen"));
    }
    void ownProcess()
    {
        ProcessTable table(SystemPaths{}, std::thread::hardware_concurrency());
        (void)table.scan(steadySeconds());
        QTest::qWait(50);
        const auto *self = findSample(table.scan(steadySeconds()), getpid());
        QVERIFY(self != nullptr);
        QCOMPARE(self->user, getuid());
        QVERIFY(self->memoryBytes > 1'000'000);
        const auto handle = ProcessHandle::open(kProc, self->key);
        QVERIFY(handle.has_value());
        const auto readings = readProcessDetails(kProc, *handle);
        const auto value = [&](MetricId metric) { return *std::ranges::find(readings, metric, &Reading::metric); };
        QCOMPARE(value(MetricId::StatusTgid).value, (std::variant<double, std::string>(std::to_string(getpid()))));
        QVERIFY(std::get<double>(value(MetricId::MemoryPss).value) > 0);
        QVERIFY(std::get<double>(value(MetricId::ProcessOpenFiles).value) >= 3);
        // Every catalogue entry of a process is answered, also when only with the reason why not.
        for (const MetricInfo &info : metricCatalogue())
            if (info.id.starts_with("process."))
                QVERIFY2(std::ranges::contains(readings, info.metric, &Reading::metric), info.id.data());
    }
    void lists()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const auto self = ProcessHandle::open(kProc, keyOf(getpid()));
        QVERIFY(self.has_value());
        const auto connections = readProcessList(*self, ProcessList::Connections);
        QVERIFY(connections.has_value());
        const std::string address = "127.0.0.1:" + std::to_string(server.serverPort());
        QVERIFY(std::ranges::any_of(connections->rows, [&](const auto &row) { return row[1] == address && row[3] == "Listening"; }));
        for (const auto list : {ProcessList::Threads, ProcessList::Files, ProcessList::Environment, ProcessList::Limits}) {
            const auto table = readProcessList(*self, list);
            QVERIFY(table.has_value() && !table->rows.empty());
            for (const auto &row : table->rows)
                QCOMPARE(row.size(), table->columns.size());
        }
        // Files with a name first, the rest in words.
        const auto files = readProcessList(*self, ProcessList::Files);
        QVERIFY(std::ranges::none_of(files->rows, [](const auto &row) { return row[1].starts_with("socket:[") || row[1].starts_with("anon_inode:"); }));
        QVERIFY(std::ranges::is_partitioned(files->rows, [](const auto &row) { return row[1].starts_with("/"); }));
        QCOMPARE(openedText("/home/a b.txt"), std::string("/home/a b.txt"));
        QCOMPARE(openedText("socket:[12]"), std::string("Socket 12"));
        QCOMPARE(openedText("anon_inode:[eventfd]"), std::string("Inside Linux: eventfd"));
        QCOMPARE(openedText("anon_inode:inotify"), std::string("Inside Linux: inotify"));
        QCOMPARE(openedText("/memfd:pulse (deleted)"), std::string("Shared memory: pulse"));
        for (const char *odd : {"", "socket:[", "socket:[]", "/memfd:"})
            QCOMPARE(openedText(odd), std::string(odd));
        // Words, not the kernel's codes.
        const auto limits = readProcessList(*self, ProcessList::Limits);
        QVERIFY(std::ranges::any_of(limits->rows, [](const auto &row) { return row[0] == "Open files"; }));
        QVERIFY(std::ranges::none_of(limits->rows, [](const auto &row) { return row[1] == "unlimited" || row[0].starts_with("Max "); }));
        const auto threads = readProcessList(*self, ProcessList::Threads);
        QVERIFY(std::ranges::any_of(threads->rows, [](const auto &row) { return row[2] == stateName('R'); }));
        QCOMPARE(stateName('S'), std::string_view("Sleeping"));
        QVERIFY(!stateName('?').empty());
    }
    void otherUsersProcessNeedsAdmin()
    {
        struct stat owner {};
        if (stat("/proc/1", &owner) != 0 || owner.st_uid == geteuid() || geteuid() == 0)
            QSKIP("needs a process of another user (not available in the build sandbox)");
        const auto process = ProcessHandle::open(kProc, keyOf(1));
        QVERIFY(process.has_value());
        QCOMPARE(readProcessList(*process, ProcessList::Files).error(), ProcessError::NeedsAdmin);
        QCOMPARE(readProcessList(*process, ProcessList::Environment).error(), ProcessError::NeedsAdmin);
        const auto readings = readProcessDetails(kProc, *process);
        for (const MetricId metric : {MetricId::IoReadBytes, MetricId::MemoryPss, MetricId::ProcessOpenFiles, MetricId::ProcessProgram})
            QCOMPARE(std::ranges::find(readings, metric, &Reading::metric)->status, Status::NeedsAdmin);
        const auto kernel = keyOf(2);
        QCOMPARE(controlProcess(kProc, kernel, ProcessAction::Quit, "").error(), ProcessError::Refused);
    }
    void control()
    {
        QProcess child;
        child.start(QStringLiteral("sleep"), {QStringLiteral("30")});
        QVERIFY(child.waitForStarted());
        const ProcessKey key = keyOf(child.processId());
        const auto state = [&] { return parseProcessStat(readFileText(key.pid)).value_or(ProcessStat{}); };
        QVERIFY(controlProcess(kProc, key, ProcessAction::Pause, "").has_value());
        QTRY_COMPARE(state().state, 'T');
        QVERIFY(controlProcess(kProc, key, ProcessAction::Resume, "").has_value());
        QTRY_COMPARE(state().state, 'S');
        QVERIFY(controlProcess(kProc, key, ProcessAction::SetPriority, "7").has_value());
        QCOMPARE(getpriority(PRIO_PROCESS, id_t(key.pid)), 7);
        QCOMPARE(controlProcess(kProc, key, ProcessAction::SetPriority, "20").error(), ProcessError::InvalidArgument);
        QCOMPARE(controlProcess(kProc, key, ProcessAction::SetThreads, "x").error(), ProcessError::InvalidArgument);
        cpu_set_t allowed;
        QCOMPARE(sched_getaffinity(0, sizeof allowed, &allowed), 0);
        int first = 0;
        while (!CPU_ISSET(first, &allowed))
            ++first;
        QVERIFY(controlProcess(kProc, key, ProcessAction::SetThreads, std::to_string(first)).has_value());
        QCOMPARE(sched_getaffinity(key.pid, sizeof allowed, &allowed), 0);
        QCOMPARE(CPU_COUNT(&allowed), 1);
        // The right number with another start time is another process: hands off.
        QCOMPARE(controlProcess(kProc, {key.pid, key.startTicks + 1}, ProcessAction::ForceQuit, "").error(), ProcessError::Gone);
        QVERIFY(!child.waitForFinished(100));
        QVERIFY(controlProcess(kProc, key, ProcessAction::Quit, "").has_value());
        QVERIFY(child.waitForFinished(3000));
        QCOMPARE(controlProcess(kProc, key, ProcessAction::Quit, "").error(), ProcessError::Gone);
    }
    void protectedProcesses()
    {
        QCOMPARE(controlProcess(kProc, {1, 0}, ProcessAction::Quit, "").error(), ProcessError::Refused);
        QCOMPARE(controlProcess(kProc, {0, 0}, ProcessAction::Quit, "").error(), ProcessError::Refused);
        QCOMPARE(controlProcess(kProc, {-1, 0}, ProcessAction::ForceQuit, "").error(), ProcessError::Refused);  // would mean "everything"
    }

private:
    QByteArray m_text;
    std::string_view readFileText(pid_t pid)
    {
        QFile file(QStringLiteral("/proc/%1/stat").arg(pid));
        m_text = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        return {m_text.constData(), size_t(m_text.size())};
    }
};
QTEST_GUILESS_MAIN(TestProcesses)
#include "test_processes.moc"
