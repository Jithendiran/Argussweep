// argussweepctl: the readings in a terminal. For scripts, and for finding out which side of a fault is wrong.
// `top` in a terminal is the live view; piped to a file or a program it prints once.
#include "cli/live.h"
#include "cli/terminal.h"
#include "client/dbus_calls.h"
#include "client/dbus_source.h"
#include "client/format.h"
#include "client/unit_settings.h"
#include "product.h"

#include <KConfigGroup>
#include <KSharedConfig>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QTextStream>
#include <algorithm>
#include <array>
#include <cstdio>
#include <unistd.h>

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

// Sends what was written on its way. A full disk must not pass for success: a script would take a cut answer for a whole one.
int written()
{
    out().flush();
    if (out().status() == QTextStream::Ok && std::fflush(stdout) == 0 && std::ferror(stdout) == 0)
        return EXIT_SUCCESS;
    return fail(u"Could not write the output."_s);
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

// The settings file of the window. A second copy for development has one of its own: cmake/Product.cmake.
KSharedConfig::Ptr settingsFile()
{
    const QString name = QString::fromLatin1(argussweep::product::kConfigName);
    return KSharedConfig::openConfig(name.isEmpty() ? u"argussweeprc"_s : name);
}

// The units the person chose in the window. What is written for people uses them; `--raw` never does.
const UnitChoices &chosenUnits()
{
    static const UnitChoices units = unitChoices(readUnitSettings(settingsFile()->group(u"General"_s)));
    return units;
}

// One line for each reading: its label, and its value or why there is none.
void printReadings(const QList<Reading> &readings, const Catalogue &catalogue)
{
    qsizetype name = 36;  // the longest names are longer than this
    for (const Reading &reading : readings)
        name = std::max(name, reading.id.size() + 1);
    for (const Reading &reading : readings) {
        const MetricInfo info = catalogue.value(reading.id);
        const QString value = info.access == u"private" && reading.status == ReadingStatus::Ok ? u"(hidden, use --private)"_s : formatReading(reading, info, chosenUnits());
        out() << "    " << reading.id.leftJustified(name) << (value.isEmpty() ? u"-"_s : value) << '\n';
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
        const QStringList lists{u"threads"_s, u"files"_s, u"connections"_s, u"environment"_s, u"limits"_s};
        if (arguments.size() > 2 && !lists.contains(arguments.at(2)))
            return u"There is no list \"%1\". Lists: %2"_s.arg(arguments.at(2), lists.join(u' '));
    }
    return {};
}

// What was asked for and does nothing is said, and the command is still done: a script may rely on it.
void sayWhatIsNotUsed(const QStringList &arguments, bool raw)
{
    const QString command = arguments.value(0);
    const qsizetype most = command == u"devices" ? arguments.size() : command == u"process" ? 3 : 1;
    QTextStream err(stderr);
    for (const QString &argument : arguments.mid(most))
        err << u"\"%1\" is not used by \"%2\"; it is ignored."_s.arg(argument, command) << Qt::endl;
    if (raw && command != u"devices" && command != u"top")
        err << u"--raw is only for \"devices\" and \"top\"; it is ignored."_s << Qt::endl;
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
        // `top` and `process` ask for a device topic too (memory-reads): only the answers about processes count for them,
        // or one reading would be taken for two.
        const bool ofProcesses = name == u"top" || name == u"process";
        connect(&m_source, &MonitorSource::devicesChanged, this, [this, name, ofProcesses] {
            if (!ofProcesses && ++m_samples == kNeededSamples)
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
    static void finish() { QCoreApplication::exit(written()); }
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
        if (m_source.devices().isEmpty())
            QTextStream(stderr) << u"This computer reports no such device."_s << Qt::endl;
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
        out() << all.size() << " processes\n";
        // The titles and then the rows. A column is as wide as it usually needs, and wider when a figure asks for it.
        constexpr std::size_t kColumns = 8;
        std::array<qsizetype, kColumns> widths{7, 7, 6, 11, 11, 11, 11, 11};
        QList<std::array<QString, kColumns>> table{{u"PID"_s, u"CPU"_s, u"GPU"_s, u"MEMORY"_s, u"READ"_s, u"WRITE"_s, u"DOWNLOAD"_s, u"UPLOAD"_s}};
        QStringList names{u"NAME (APP)"_s};
        for (const Process &p : all.first(std::min<qsizetype>(kRows, all.size()))) {
            // A process that started since the last reading has no shares or speeds yet: a dash, never 0.
            const auto measured = [&](const QString &value) { return (p.flags & RatesWaiting) != 0 ? u"-"_s : value; };
            const auto hidden = [&](ProcessFlag flag, const QString &value) { return (p.flags & flag) != 0 ? u"admin"_s : measured(value); };
            table.append({QString::number(p.key.pid), measured(formatNumber(u"percent", p.cpu, chosenUnits())),
                          hidden(DevicesDenied, formatNumber(u"percent", p.gpu, chosenUnits())), formatNumber(u"bytes", double(p.memory), chosenUnits()),
                          hidden(IoDenied, formatNumber(u"bytes/s", p.read, chosenUnits())),
                          hidden(IoDenied, formatNumber(u"bytes/s", p.write, chosenUnits())),
                          hidden(DevicesDenied, formatNumber(u"net-bytes/s", p.receive, chosenUnits())),
                          hidden(DevicesDenied, formatNumber(u"net-bytes/s", p.send, chosenUnits()))});
            names.append(u"%1 (%2)"_s.arg(p.name, p.app));
        }
        for (const auto &row : std::as_const(table))
            for (std::size_t i = 0; i < kColumns; ++i)
                widths[i] = std::max(widths[i], row[i].size() + 1);
        for (qsizetype line = 0; line < table.size(); ++line) {
            for (std::size_t i = 0; i < kColumns; ++i)
                out() << table[line][i].rightJustified(widths[i]);
            out() << "  " << names[line] << '\n';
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
            return m_source.list(this, found->key, list, [list, raw = m_raw](const auto &table) {
                if (!table)
                    return QCoreApplication::exit(fail(table.error() == SourceError::NeedsAdmin
                                                           ? u"Only the administrator may see this of another user's process. "
                                                             "In \"top\", U unlocks it."_s
                                                           : u"This list could not be read."_s));
                out() << table->columns.join(u" | "_s) << '\n';
                for (QStringList row : table->rows) {
                    if (list == u"limits" && !raw)
                        for (QString &cell : row)
                            cell = formatLimit(cell, chosenUnits());
                    out() << row.join(u" | "_s) << '\n';
                }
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
    if (reply.type() == QDBusMessage::ErrorMessage) {
        // Not there, or no bus to ask on: said as the other commands say it.
        const auto error = QDBusError(reply).type();
        const bool unanswered = error == QDBusError::ServiceUnknown || error == QDBusError::NoReply || error == QDBusError::Disconnected
                                || error == QDBusError::NoServer || error == QDBusError::TimedOut;
        return fail(unanswered ? u"No answer from the monitor service."_s : reply.errorMessage());
    }
    out() << "memory   " << formatNumber(u"bytes", reply.arguments().value(0).toDouble(), chosenUnits()) << "\nclients  " << reply.arguments().value(1).toUInt()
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
    return written();
}

// The columns of the live view are kept in the settings file of the window, in a group of their own.
const QString kViewGroup = u"Terminal"_s, kViewWidths = u"ColumnWidths"_s;

// What was kept; the view drops what makes no sense.
argussweep::cli::TableLayout readLayout(const KConfigGroup &group)
{
    argussweep::cli::TableLayout layout{group.readEntry("Columns", QStringList()), {}};
    const KConfigGroup widths = group.group(kViewWidths);
    for (const QString &column : widths.keyList())
        layout.widths.insert(column, widths.readEntry(column, 0));
    return layout;
}

// Keeps it; written only when the person changes something.
void writeLayout(KConfigGroup group, const argussweep::cli::TableLayout &layout)
{
    if (layout.columns.isEmpty())
        group.deleteEntry("Columns");
    else
        group.writeEntry("Columns", layout.columns);
    KConfigGroup widths = group.group(kViewWidths);
    widths.deleteGroup();
    for (auto width = layout.widths.cbegin(); width != layout.widths.cend(); ++width)
        widths.writeEntry(width.key(), width.value());
    group.sync();
}

// The live view, until the person ends it.
int runLive(const QDBusConnection &bus)
{
    DBusSource source(bus);
    AdminAccess admin(QDBusConnection::systemBus());
    argussweep::cli::LiveView view(source, &admin);
    const KSharedConfig::Ptr config = settingsFile();
    view.setUnits(chosenUnits());
    view.setTableLayout(readLayout(config->group(kViewGroup)));
    QObject::connect(&view, &argussweep::cli::LiveView::layoutChanged, &view,
                     [&] { writeLayout(config->group(kViewGroup), view.tableLayout()); });
    argussweep::cli::Terminal terminal;
    if (!terminal.open())
        return fail(u"This terminal cannot be used."_s);
    // Several changes at the same moment are drawn once.
    QTimer redraw;
    redraw.setSingleShot(true);
    redraw.setInterval(0);
    QObject::connect(&redraw, &QTimer::timeout, &view, [&] {
        const auto [width, height] = terminal.size();
        terminal.draw(view.frame(width, height));
    });
    const auto later = [&redraw] { redraw.start(); };
    QObject::connect(&view, &argussweep::cli::LiveView::changed, &redraw, later);
    QObject::connect(&terminal, &argussweep::cli::Terminal::resized, &redraw, later);
    QObject::connect(&terminal, &argussweep::cli::Terminal::pressed, &view, &argussweep::cli::LiveView::press);
    QObject::connect(&terminal, &argussweep::cli::Terminal::closed, qApp, &QCoreApplication::quit);
    QObject::connect(&view, &argussweep::cli::LiveView::quit, qApp, &QCoreApplication::quit, Qt::QueuedConnection);
    view.start();
    redraw.start();
    const int code = QCoreApplication::exec();
    if (admin.unlocked())
        admin.lock();  // the permission is given back with the view
    return code;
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
                                      "  top                  live view of the computer (keys: ?); piped: the busiest processes, once\n"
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

    const QString command = options.positionalArguments().value(0);
    if (!command.isEmpty() && !QStringList{u"devices"_s, u"top"_s, u"process"_s, u"metrics"_s, u"diagnostics"_s}.contains(command)) {
        fail(u"There is no command \"%1\"."_s.arg(command));
        options.showHelp(EXIT_FAILURE);
    }
    sayWhatIsNotUsed(options.positionalArguments(), options.isSet(u"raw"_s));

    const QDBusConnection bus = QDBusConnection::sessionBus();
    if (options.positionalArguments().value(0) == u"diagnostics")
        return printDiagnostics(bus);
    if (options.positionalArguments().value(0) == u"top" && !options.isSet(u"raw"_s) && ::isatty(STDIN_FILENO) != 0 && ::isatty(STDOUT_FILENO) != 0)
        return runLive(bus);
    DBusSource source(bus);
    Command asked(source, options);
    if (!asked.start())
        options.showHelp(EXIT_FAILURE);
    return QCoreApplication::exec();
}
