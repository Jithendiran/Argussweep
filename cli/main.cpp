// argussweepctl: the readings in a terminal. For scripts, and for finding out which side of a fault is wrong.
#include "client/dbus_calls.h"
#include "client/dbus_source.h"
#include "client/format.h"
#include "product.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QTextStream>
#include <algorithm>

using namespace Qt::StringLiterals;
using namespace argussweep::client;

namespace {

constexpr int kIntervalMs = 500;
constexpr int kNeededSamples = 2;  // rates need two readings
constexpr int kGiveUpMs = 10'000;

// Standard output, for text.
QTextStream &out()
{
    static QTextStream stream(stdout);
    return stream;
}

// Writes the reason to standard error and returns the exit code for it.
int fail(const QString &text)
{
    QTextStream(stderr) << text << Qt::endl;
    return EXIT_FAILURE;
}

// For scripts: the exact number or text, in the base units of the service.
QString rawValue(const QVariant &value)
{
    return value.typeId() == QMetaType::Double ? QString::number(value.toDouble(), 'g', 15) : value.toString().simplified();
}

// "device=first,second,count", separated by ";".
QString rawUses(const QList<DeviceUse> &uses)
{
    QStringList parts;
    for (const DeviceUse &use : uses)
        parts.append(u"%1=%2,%3,%4"_s.arg(use.device, rawValue(use.first), rawValue(use.second)).arg(use.count));
    return parts.join(u';');
}

// One line for each reading: its label, and its value or why there is none.
void printReadings(const QList<Reading> &readings, const Catalogue &catalogue)
{
    for (const Reading &reading : readings) {
        const MetricInfo info = catalogue.value(reading.id);
        const QString value = info.access == u"private" && reading.status == ReadingStatus::Ok ? u"(hidden, use --private)"_s : formatReading(reading, info);
        out() << "    " << reading.id.leftJustified(36) << value << '\n';
    }
}

// Why these arguments cannot be asked for, or nothing. `topics` are the ones `devices` shows. Checked here because
// the service is silent about a topic it does not have.
QString argumentFault(const QStringList &arguments, const QStringList &topics)
{
    const QString command = arguments.value(0);
    if (command == u"devices")
        for (const QString &topic : arguments.mid(1)) {
            if (topic == u"processes" || topic == u"memory-reads")
                return u"\"%1\" is not a topic of devices. \"top\" shows the processes."_s.arg(topic);
            if (!topics.contains(topic))
                return u"There is no topic \"%1\". Topics: %2"_s.arg(topic, topics.join(u' '));
        }
    if (command == u"process" && arguments.size() > 1) {
        bool isNumber = false;
        arguments.at(1).toUInt(&isNumber);
        if (!isNumber)
            return u"\"%1\" is not a process number."_s.arg(arguments.at(1));
    }
    return {};
}

class Command : public QObject {
public:
    Command(DBusSource &source, const QCommandLineParser &options) : m_source(source), m_arguments(options.positionalArguments()), m_private(options.isSet(u"private"_s)), m_raw(options.isSet(u"raw"_s))
    {
        QTimer::singleShot(kGiveUpMs, this, [] { QCoreApplication::exit(fail(u"No answer from the monitor service."_s)); });
    }

    [[nodiscard]] bool start()
    {
        const QString name = m_arguments.value(0);
        if (name == u"devices" && m_arguments.size() > 1)
            m_source.want(m_arguments.mid(1), kIntervalMs);
        else if (name == u"top" || (name == u"process" && m_arguments.size() > 1))
            m_source.want({u"processes"_s, u"memory-reads"_s}, kIntervalMs);
        else if (name == u"metrics")
            m_source.want({u"cpu"_s}, kIntervalMs);
        else
            return false;
        connect(&m_source, &MonitorSource::devicesChanged, this, [this, name] {
            if (++m_samples == kNeededSamples)
                name == u"metrics" ? printCatalogue() : printDevices();
        });
        connect(&m_source, &MonitorSource::processesChanged, this, [this, name] {
            if (++m_samples == kNeededSamples)
                name == u"top" ? printTop() : printProcess();
        });
        return true;
    }

private:
    [[nodiscard]] Catalogue catalogue() const
    {
        Catalogue all = m_source.catalogue();
        if (m_private)
            for (MetricInfo &info : all)
                info.access.clear();
        return all;
    }
    static void finish()
    {
        out().flush();
        QCoreApplication::quit();
    }
    // One line for each reading: device, kind, name, reading, status, value.
    void printRawDevices() const
    {
        const Catalogue known = catalogue();
        for (const Device &device : m_source.devices())
            for (const Reading &reading : device.readings) {
                const bool hidden = known.value(reading.id).access == u"private";
                out() << device.id << '\t' << device.kind << '\t' << device.name.simplified() << '\t' << reading.id << '\t' << int(reading.status) << '\t'
                      << (hidden ? QString() : rawValue(reading.value)) << '\n';
            }
        finish();
    }
    // Every process, one line each, the columns named in the first line.
    void printRawProcesses() const
    {
        out() << "pid\tparent\tuser\tstate\tthreads\tnice\tcpu\tmemory\tread\twrite\tgpu\tflags\tswap\treadTotal\twriteTotal\tgpuMemory\t"
                 "connections\treceive\tsend\tname\tapp\tuses\n";
        for (const Process &p : m_source.processes())
            out() << p.key.pid << '\t' << p.parent << '\t' << p.user << '\t' << p.state << '\t' << p.threads << '\t' << p.nice << '\t' << p.cpu << '\t'
                  << p.memory << '\t' << rawValue(p.read) << '\t' << rawValue(p.write) << '\t' << p.gpu << '\t' << p.flags << '\t' << p.swap << '\t'
                  << p.readTotal << '\t' << p.writeTotal << '\t' << p.gpuMemory << '\t' << p.connections << '\t' << rawValue(p.receive) << '\t'
                  << rawValue(p.send) << '\t' << p.name.simplified() << '\t' << p.app << '\t' << rawUses(p.uses) << '\n';
        finish();
    }
    void printDevices() const
    {
        if (m_raw)
            return printRawDevices();
        for (const Device &device : m_source.devices()) {
            out() << device.kind << "  " << device.name << "  [" << device.id << "]\n";
            printReadings(device.readings, catalogue());
        }
        finish();
    }
    void printCatalogue() const
    {
        QList<MetricInfo> all = m_source.catalogue().values();
        std::ranges::sort(all, {}, &MetricInfo::id);
        for (const MetricInfo &info : all)
            out() << info.id.leftJustified(44) << info.unit.leftJustified(9) << info.access.leftJustified(9) << info.label << '\n';
        finish();
    }
    void printTop() const
    {
        if (m_raw)
            return printRawProcesses();
        constexpr int kRows = 20;
        QList<Process> all = m_source.processes();
        std::ranges::sort(all, std::greater{}, &Process::cpu);
        out() << all.size() << " processes\n    PID    CPU  GPU     MEMORY       READ      WRITE   DOWNLOAD     UPLOAD  NAME (APP)\n";
        for (const Process &p : all.first(std::min<qsizetype>(kRows, all.size()))) {
            const auto hidden = [&](ProcessFlag flag, const QString &value) { return (p.flags & flag) != 0 ? u"admin"_s : value; };
            out() << QString::number(p.key.pid).rightJustified(7) << formatNumber(u"percent", p.cpu).rightJustified(7)
                  << formatNumber(u"percent", p.gpu).rightJustified(6) << formatNumber(u"bytes", double(p.memory)).rightJustified(11)
                  << hidden(IoDenied, formatNumber(u"bytes/s", p.read)).rightJustified(11)
                  << hidden(IoDenied, formatNumber(u"bytes/s", p.write)).rightJustified(11)
                  << hidden(DevicesDenied, formatNumber(u"net-bytes/s", p.receive)).rightJustified(11)
                  << hidden(DevicesDenied, formatNumber(u"net-bytes/s", p.send)).rightJustified(11) << "  " << p.name << " (" << p.app << ")\n";
        }
        finish();
    }
    void printProcess()
    {
        const quint32 pid = m_arguments.at(1).toUInt();
        const auto found = std::ranges::find_if(m_source.processes(), [pid](const Process &p) { return p.key.pid == pid; });
        if (found == m_source.processes().cend())
            return QCoreApplication::exit(fail(u"There is no process %1."_s.arg(pid)));
        if (const QString list = m_arguments.value(2); !list.isEmpty()) {
            if (list == u"environment" && !m_private)
                return QCoreApplication::exit(fail(u"Launch settings can contain passwords. Add --private to show them."_s));
            return m_source.list(this, found->key, list, [](const auto &table) {
                if (!table)
                    return QCoreApplication::exit(fail(u"This list could not be read."_s));
                out() << table->columns.join(u" | "_s) << '\n';
                for (const QStringList &row : table->rows)
                    out() << row.join(u" | "_s) << '\n';
                finish();
            });
        }
        m_source.details(this, found->key, [this](const auto &readings) {
            if (!readings)
                return QCoreApplication::exit(fail(u"The process has ended."_s));
            printReadings(*readings, catalogue());
            finish();
        });
    }

    DBusSource &m_source;
    QStringList m_arguments;
    bool m_private;
    bool m_raw;
    int m_samples = 0;
};

// How much memory the service uses and how long each topic takes.
int printDiagnostics(const QDBusConnection &bus)
{
    const QString service = QString::fromLatin1(argussweep::product::kServiceName);
    const QDBusMessage reply = bus.call(
        QDBusMessage::createMethodCall(service, QString::fromLatin1(argussweep::product::kServicePath), service, u"GetDiagnostics"_s));
    if (reply.type() == QDBusMessage::ErrorMessage)
        return fail(reply.errorMessage());
    out() << "memory   " << formatNumber(u"bytes", reply.arguments().value(0).toDouble()) << "\nclients  " << reply.arguments().value(1).toUInt()
          << "\nevery    " << reply.arguments().value(2).toUInt() << " ms\n\nTOPIC        SAMPLES   LAST ms   LONGEST ms\n";
    const auto timings = reply.arguments().value(3).value<QDBusArgument>();
    timings.beginArray();
    while (!timings.atEnd()) {
        QString topic;
        quint64 samples = 0;
        double last = 0, longest = 0;
        timings.beginStructure();
        timings >> topic >> samples >> last >> longest;
        timings.endStructure();
        out() << topic.leftJustified(12) << QString::number(samples).rightJustified(8) << QString::number(last, 'f', 2).rightJustified(10)
              << QString::number(longest, 'f', 2).rightJustified(13) << '\n';
    }
    timings.endArray();
    out().flush();
    return EXIT_SUCCESS;
}

}  // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationVersion(QString::fromLatin1(argussweep::product::kVersion));
    QCommandLineParser options;
    QStringList topics{
#define ARGUSSWEEP_TOPIC(name, text) QStringLiteral(text),
#include "core/topics.def"
#undef ARGUSSWEEP_TOPIC
    };
    topics.removeOne(u"processes"_s);  // `top` shows those
    topics.removeOne(u"memory-reads"_s);
    options.setApplicationDescription(u"Shows the readings of the monitor service.\n\n"
                                      "  devices TOPIC...     %1\n"
                                      "  top                  the busiest processes\n"
                                      "  process PID [LIST]   details, or one list: threads files connections environment limits\n"
                                      "  metrics              every reading with its unit\n"
                                      "  diagnostics          how long each topic takes to read"_s.arg(topics.join(u' ')));
    options.addHelpOption();
    options.addVersionOption();
    options.addOption({u"private"_s, u"Also show command lines and launch settings."_s});
    options.addOption({u"raw"_s, u"With devices and top: tab-separated exact numbers in base units, for scripts."_s});
    options.addPositionalArgument(u"command"_s, u"What to show."_s);
    options.process(app);
    if (const QString fault = argumentFault(options.positionalArguments(), topics); !fault.isEmpty())
        return fail(fault);

    const QDBusConnection bus = QDBusConnection::sessionBus();
    if (options.positionalArguments().value(0) == u"diagnostics")
        return printDiagnostics(bus);
    DBusSource source(bus);
    Command command(source, options);
    if (!command.start())
        options.showHelp(EXIT_FAILURE);
    return QCoreApplication::exec();
}
