// app_screenshots FOLDER: the pictures of the README. The real window and the real live view of argussweepctl, fed with
// invented hardware and programs from tests/mock/, so that a picture shows nothing of the computer it is made on.
#include "app_window.h"
#include "cli/live.h"
#include "core/metrics.h"
#include "product.h"

#include <QDBusMetaType>
#include <QDBusVirtualObject>
#include <QDir>
#include <QFontDatabase>
#include <QPainter>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>
#include <cmath>
#include <cstring>
#include <pwd.h>
#include <sys/syscall.h>
#include <sys/utsname.h>
#include <unistd.h>

using namespace Qt::StringLiterals;
using namespace argussweep;

// The pictures show no name of a real person: this takes the place of the function of the C library.
extern "C" int getpwuid_r(uid_t id, passwd *entry, char *buffer, size_t size, passwd **result)
{
    static char folder[] = "/home/user";
    const char *const name = id == 0 ? "root" : "user";
    if (size <= std::strlen(name))
        return ERANGE;
    *entry = {};
    entry->pw_name = std::strcpy(buffer, name);
    entry->pw_uid = id;
    entry->pw_dir = folder;
    *result = entry;
    return 0;
}

// Nor the name of the computer, which the live view shows in its first line.
extern "C" int uname(utsname *names) noexcept
{
    const int result = static_cast<int>(::syscall(SYS_uname, names));
    if (result == 0)
        std::strcpy(names->nodename, "computer");
    return result;
}

namespace argussweep::client {
// The test is the helper here, so it also writes what the app only reads.
QDBusArgument &operator<<(QDBusArgument &out, const Reading &reading)
{
    out.beginStructure();
    out << reading.id << uchar(reading.status) << QDBusVariant(reading.value);
    out.endStructure();
    return out;
}
// The same for a device.
QDBusArgument &operator<<(QDBusArgument &out, const Device &device)
{
    out.beginStructure();
    out << device.id << device.kind << device.parent << device.name << device.readings;
    out.endStructure();
    return out;
}
}  // namespace argussweep::client

namespace {

// The lines of a file of tests/mock/, which the build copies next to the program, each cut at its tabs. Empty lines and lines with # are notes.
QList<QStringList> table(const QString &name)
{
    QFile file(QCoreApplication::applicationDirPath() + u"/mock/"_s + name);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        qFatal("cannot read %ls", qUtf16Printable(file.fileName()));
    QList<QStringList> rows;
    while (!file.atEnd())
        if (const QString line = QString::fromUtf8(file.readLine()).remove(u'\n'); !line.isEmpty() && !line.startsWith(u'#'))
            rows.append(line.split(u'\t'));
    return rows;
}

// A value that moves like a measured one: `base`, up and down by at most `swing`.
double moving(double base, double swing, double seconds, int which)
{
    const double slow = std::sin(seconds / 6.5 + which * 1.7), quick = std::sin(seconds / 1.9 + which * 4.1), spike = std::pow(std::sin(seconds / 11.0 + which), 12);
    // Changes with every reading: real graphs are never smooth.
    const double chance = std::sin(std::floor(seconds) * 12.9898 + which * 78.233) * 43758.5453, jitter = chance - std::floor(chance) - 0.5;
    return std::max(0.0, base + swing * (0.3 * slow + 0.2 * quick + 0.25 * spike + 0.5 * jitter));
}

class MockSource final : public client::MonitorSource {
public:
    // `manual`: new readings come only from step(), so that a long history is there at once.
    explicit MockSource(bool manual = false) : m_manual(manual)
    {
        const auto text = [](std::string_view from) { return QString::fromUtf8(from.data(), qsizetype(from.size())); };
        for (const MetricInfo &info : metricCatalogue())
            m_catalogue.insert(text(info.id), {text(info.id), text(info.label), text(unitName(info.unit)), text(accessName(info.access)),
                                              text(sectionName(info.section)), text(info.source), text(info.help)});
        m_rows = table(u"devices.tsv"_s);
        m_apps = table(u"processes.tsv"_s);
        m_clock.start();
        connect(&m_timer, &QTimer::timeout, this, &MockSource::read);
    }

    void want(const QStringList &, int intervalMs) override
    {
        if (m_manual)
            return;
        m_timer.start(intervalMs);
        QTimer::singleShot(0, this, &MockSource::read);
    }
    // One new reading, as if `seconds` had passed since the last one.
    void step(double seconds)
    {
        m_ahead += seconds;
        read();
    }
    State state() const override { return State::Live; }
    const client::Catalogue &catalogue() const override { return m_catalogue; }
    const QList<client::Device> &devices() const override { return m_devices; }
    const QList<client::Process> &processes() const override { return m_processes; }
    void details(QObject *, const client::ProcessKey &, client::Answer<QList<client::Reading>> answer) override
    {
        answer(std::unexpected(client::SourceError::Unavailable));
    }
    void list(QObject *, const client::ProcessKey &, const QString &, client::Answer<client::TextTable> answer) override
    {
        answer(std::unexpected(client::SourceError::Unavailable));
    }
    void control(QObject *, const client::ProcessKey &, const QString &, const QString &, client::Answer<bool> answer) override
    {
        answer(std::unexpected(client::SourceError::Unavailable));
    }

    // One reading of one device, as it is now.
    [[nodiscard]] client::Reading reading(const QString &metric, const QString &value) const
    {
        if (m_catalogue.value(metric).unit == u"text")
            return {metric, client::ReadingStatus::Ok, value};
        const QStringList parts = value.split(u'~');
        const double base = parts.first().toDouble();
        return {metric, client::ReadingStatus::Ok,
                parts.size() < 2 ? base : moving(base, parts.at(1).toDouble(), seconds(), int(qHash(metric, 7U) % 17))};
    }

private:
    // Since the start, as far as the readings are concerned.
    [[nodiscard]] double seconds() const { return double(m_clock.elapsed()) / 1000 + m_ahead; }
    // New readings, as the service sends them.
    void read()
    {
        readDevices();
        readProcesses();
        Q_EMIT devicesChanged();
        Q_EMIT processesChanged();
    }
    void readDevices()
    {
        m_devices.clear();
        for (const QStringList &row : std::as_const(m_rows)) {
            if (m_devices.isEmpty() || m_devices.last().id != row.at(0))
                m_devices.append({row.at(0), row.at(1), row.at(2), row.at(3), {}});
            client::Reading one = reading(row.at(4), row.at(5));
            if (one.id == u"cpu.power")  // as on a real computer: only the helper may read it
                one = {one.id, client::ReadingStatus::NeedsAdmin, 0.0};
            m_devices.last().readings.append(one);
        }
    }
    void readProcesses()
    {
        constexpr double kKiB = 1024, kMiB = 1024 * 1024;
        const double at = seconds();
        m_processes.clear();
        quint32 pid = 1200;
        int which = 0;
        for (const QStringList &row : std::as_const(m_apps)) {
            const QString app = row.at(0);
            const bool kernel = app == u"kernel";
            const int count = row.at(3).toInt();
            const auto number = [&](int column) { return row.at(column).toDouble(); };
            const auto now = [&](int column) { return moving(number(column), number(column) * 0.5, at, ++which); };
            const double cpu = now(5), read = now(7) * kKiB, write = now(8) * kKiB, gpu = now(9), receive = now(10) * kKiB, send = now(11) * kKiB;
            for (int i = 0; i < count; ++i) {
                // The first process of an app does half of the work, the others share the rest.
                const double share = count == 1 ? 1 : i == 0 ? 0.5 : 0.5 / (count - 1);
                client::Process process;
                process.key = {++pid, 5000U + pid};
                process.user = row.at(4) == u"root" ? 0 : getuid();
                process.app = kernel ? QString() : app;
                process.name = kernel ? u"kworker/%1"_s.arg(i) : row.at(1).toLower().replace(u' ', u'-');
                process.state = u"S"_s;
                process.threads = kernel ? 1 : 4;
                process.flags = kernel ? quint32(client::KernelThread) : 0;
                process.cpu = cpu * share;
                process.memory = quint64(number(6) * kMiB * share);
                process.read = read * share;
                process.write = write * share;
                process.readTotal = quint64(number(7) * kMiB * share);
                process.writeTotal = quint64(number(8) * kMiB * share);
                process.gpu = gpu * share;
                process.receive = receive * share;
                process.send = send * share;
                if (i == 0 && number(9) > 0) {
                    process.flags |= client::UsesGpu;
                    process.gpuMemory = quint64(number(6) * kMiB / 8);
                    process.gpuReserved = process.gpuMemory / 4 * 3;  // most of it on the card
                    process.gpuShared = process.gpuMemory - process.gpuReserved;
                    process.gpuSplit = true;
                    process.uses.append({u"gpu:card0"_s, gpu * share, double(process.gpuMemory), 1});
                    process.uses.append({u"gpu-memory:card0"_s, double(process.gpuReserved), double(process.gpuShared), 1});
                }
                if (i == 0 && number(10) > 0) {
                    process.flags |= client::UsesNetwork;
                    process.connections = 3;
                    process.uses.append({u"net:wlan0"_s, receive * share, send * share, 3});
                }
                if (i == 0 && number(12) > 0) {
                    process.openFiles = quint32(number(12));
                    process.uses.append({u"volume:259:3"_s, 0, 0, process.openFiles});
                }
                m_processes.append(process);
            }
        }
    }

    client::Catalogue m_catalogue;
    QList<QStringList> m_rows, m_apps;
    QList<client::Device> m_devices;
    QList<client::Process> m_processes;
    QElapsedTimer m_clock;
    QTimer m_timer;
    double m_ahead = 0;  // seconds added by step()
    bool m_manual;
};

// Answers the one question the app asks the helper without a password: how much power the processor takes.
class MockHelper final : public QDBusVirtualObject {
public:
    explicit MockHelper(const MockSource &source) : m_source(source) {}
    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &bus) override
    {
        if (message.member() != u"GetHardware")
            return false;
        QList<client::Device> devices;
        for (const QStringList &row : table(u"devices.tsv"_s))
            if (row.at(4) == u"cpu.power")
                devices.append({u"cpu-power"_s, u"cpu-power"_s, u"cpu"_s, u"Processor"_s, {m_source.reading(row.at(4), row.at(5))}});
        return bus.send(message.createReply(QVariant::fromValue(devices)));
    }

private:
    const MockSource &m_source;
};

// One of the 256 colours of a terminal, from the 16th on: a cube of colours, then greys.
QColor terminalColour(int number)
{
    if (number >= 232)
        return QColor::fromRgb(8 + (number - 232) * 10, 8 + (number - 232) * 10, 8 + (number - 232) * 10);
    const int at = number - 16;
    const auto part = [](int step) { return step == 0 ? 0 : 55 + step * 40; };
    return QColor::fromRgb(part(at / 36), part(at / 6 % 6), part(at % 6));
}

// What the terminal would show for these lines, on a dark background. Reads the colour codes of cli/canvas.cpp.
bool terminalPicture(const cli::Lines &lines, int width, const QString &file)
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPixelSize(15);
    const QFontMetricsF metrics(font);
    const int cell = static_cast<int>(std::ceil(metrics.horizontalAdvance(u'M'))), row = static_cast<int>(std::ceil(metrics.height()));
    constexpr int kEdge = 12;
    const QColor background(0x1b, 0x1e, 0x20), plain(0xd8, 0xd8, 0xd8);
    QImage picture(width * cell + 2 * kEdge, static_cast<int>(lines.size()) * row + 2 * kEdge, QImage::Format_RGB32);
    picture.fill(background);
    QPainter painter(&picture);
    const QRegularExpression part(u"\x1b\\[([0-9;]*)m|([^\x1b]+)"_s);
    for (qsizetype y = 0; y < lines.size(); ++y) {
        QColor text = plain, behind = background;
        bool bold = false;
        int x = 0;
        for (const QRegularExpressionMatch &match : part.globalMatch(lines[y].ansi())) {
            if (match.capturedLength(2) == 0) {
                const QStringList codes = match.captured(1).split(u';');
                for (qsizetype i = 0; i < codes.size(); ++i) {
                    const int code = codes[i].toInt();
                    if (code == 0)
                        text = plain, behind = background, bold = false;
                    else if (code == 1)
                        bold = true;
                    else if (code == 97)
                        text = Qt::white;
                    else if ((code == 38 || code == 48) && i + 2 < codes.size()) {
                        (code == 38 ? text : behind) = terminalColour(codes[i + 2].toInt());
                        i += 2;
                    }
                }
                continue;
            }
            for (const char32_t c : match.captured(2).toStdU32String()) {
                const QRectF place(kEdge + x++ * cell, kEdge + static_cast<int>(y) * row, cell, row);
                painter.fillRect(place, behind);
                // The blocks of the graphs and bars are drawn, as terminals do: a font leaves gaps between them.
                if (c >= U'\u2581' && c <= U'\u2588') {
                    const double high = row * (c - U'\u2580') / 8.0;
                    painter.fillRect(QRectF(place.left(), place.bottom() - high, cell, high), text);
                } else if (c == U'\u2591') {
                    painter.fillRect(place.adjusted(0, 3, -1, -3), QColor(0x3a, 0x3f, 0x44));
                } else if (c != U' ') {
                    font.setBold(bold);
                    painter.setFont(font);
                    painter.setPen(text);
                    painter.drawText(QPointF(place.left(), place.top() + metrics.ascent()), QString::fromUcs4(&c, 1));
                }
            }
        }
    }
    painter.end();
    return picture.save(file);
}

// The live view of argussweepctl: its overview, and the apps with one of them open.
void terminalPictures(client::AdminAccess &admin, const QDir &folder)
{
    constexpr int kWidth = 124, kHeight = 38, kReadings = 200;
    MockSource source(true);
    cli::LiveView view(source, &admin);
    view.start();
    for (int i = 0; i < kReadings; ++i)
        source.step(2);
    QTest::qWait(500);  // the helper's answer
    source.step(2);
    if (!terminalPicture(view.frame(kWidth, kHeight), kWidth, folder.filePath(u"terminal.png"_s)))
        ++test::problems;
    view.press({cli::Key::Text, u'2'});
    static_cast<void>(view.frame(kWidth, kHeight));
    view.press({cli::Key::Enter});
    for (int i = 0; i < kReadings; ++i)
        source.step(2);
    if (!terminalPicture(view.frame(kWidth, kHeight), kWidth, folder.filePath(u"terminal-apps.png"_s)))
        ++test::problems;
}

// The desktop entries of the invented apps: their names and icons.
void writeApps(const QString &folder)
{
    QDir().mkpath(folder + u"/applications"_s);
    for (const QStringList &row : table(u"processes.tsv"_s)) {
        if (!row.at(0).startsWith(u"mock."))
            continue;
        QFile file(folder + u"/applications/"_s + row.at(0) + u".desktop"_s);
        if (file.open(QIODevice::WriteOnly))
            file.write(u"[Desktop Entry]\nType=Application\nName=%1\nIcon=%2\nExec=true\n"_s.arg(row.at(1), row.at(2)).toUtf8());
    }
}

}  // namespace

int main(int argc, char **argv)
{
    const QTemporaryDir data, cache;
    qputenv("XDG_DATA_HOME", data.path().toUtf8());
    qputenv("XDG_CACHE_HOME", cache.path().toUtf8());
    const QApplication application(argc, argv);
    writeApps(data.path());
    test::prepareApp();
    qDBusRegisterMetaType<client::Reading>();
    qDBusRegisterMetaType<QList<client::Reading>>();
    qDBusRegisterMetaType<client::Device>();
    qDBusRegisterMetaType<QList<client::Device>>();
    const QDir folder(QApplication::arguments().value(1, u"."_s));

    // The private bus of the test: the helper's name is free there.
    QDBusConnection bus = QDBusConnection::sessionBus();
    MockSource source;
    MockHelper helper(source);
    if (!bus.registerService(QString::fromLatin1(product::kHelperName))
        || !bus.registerVirtualObject(QString::fromLatin1(product::kHelperPath), &helper))
        qFatal("the helper's name is taken: run this on a private bus");
    client::AdminAccess admin{bus};
    app::Session session{source, admin, KSharedConfig::openConfig(u"argussweep-screenshotsrc"_s)};

    app::addGlyphs();
    app::Offline offline;
    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(&offline);
    KLocalization::setupLocalizedContext(&engine);
    engine.loadFromModule("io.github.jithendiran.Argussweep", "Main");
    auto *const window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (window == nullptr)
        return EXIT_FAILURE;
    window->resize(1250, 800);
    QTest::qWait(62'000);  // the graphs show one minute

    const auto picture = [&](const QString &name, const QString &page, QSize size) {
        window->resize(size);
        QMetaObject::invokeMethod(window, "open", page, QVariant(QVariantMap()));
        QTest::qWait(2500);
        if (!window->grabWindow().save(folder.filePath(name + u".png"_s)))
            ++test::problems;
    };
    for (const char *name : {"overview", "processes", "memory", "storage"})
        picture(QString::fromLatin1(name), QString::fromLatin1(name), {1250, 800});
    picture(u"processor"_s, u"cpu"_s, {1250, 800});
    picture(u"graphics"_s, u"gpu"_s, {1250, 800});
    picture(u"storage-full"_s, u"storage"_s, {1250, 1800});
    terminalPictures(admin, folder);
    qInfo("%d problems", test::problems);
    return test::problems == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
