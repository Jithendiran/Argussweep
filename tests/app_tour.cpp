// app_tour FOLDER [page... | part PART PARTS]: opens the pages of the app with the real service, saves a picture of each, and fails when
// QML reports anything. A page is written [SIZE-]NAME[.TAB]: "cpu", "memory.1", "narrow-processes", "tall-cpu".
// "process", "device", "drive" and "service" are the details beside a page.
#include "app_window.h"

#include <QDir>
#include <QHash>
#include <QImage>
#include <QTest>
#include <algorithm>

using namespace Qt::StringLiterals;
using namespace argussweep;

namespace {

const QStringList kPages{u"overview"_s, u"processes"_s, u"process"_s, u"services"_s, u"service"_s, u"kernel"_s, u"kernel.1"_s, u"kernel.2"_s, u"kernel.3"_s,
                         u"cpu"_s, u"tall-cpu"_s, u"cpu.1"_s, u"memory"_s, u"tall-memory"_s, u"memory.1"_s, u"memory.2"_s, u"gpu"_s, u"npu"_s, u"storage"_s, u"tall-storage"_s,
                         u"drive"_s, u"network"_s, u"tall-network"_s, u"bluetooth"_s, u"media"_s, u"sensors"_s, u"power"_s, u"connected"_s, u"device"_s, u"settings"_s, u"tall-settings"_s,
                         u"about"_s, u"narrow-overview"_s, u"narrow-processes"_s, u"narrow-process"_s, u"narrow-storage"_s, u"narrow-connected"_s,
                         u"wide-overview"_s, u"wide-processes"_s, u"wide-memory"_s, u"hd-processes"_s};

const QHash<QString, QSize> kSizes{{u"tall"_s, {1250, 1900}}, {u"narrow"_s, {420, 760}}, {u"hd"_s, {1920, 1010}}, {u"wide"_s, {2540, 1340}}};

// Opens a page with the details of one thing beside it.
void inspect(test::AppWindow &app, const QString &what)
{
    const auto call = [&](const char *method, const auto &...arguments) { QMetaObject::invokeMethod(app.window, method, arguments...); };
    if (what == u"process") {
        app.open(u"processes"_s);
        QTest::qWait(1500);
        app.inspect(quint32(QCoreApplication::applicationPid()));
    } else if (what == u"service") {
        app.open(u"services"_s);
        QTest::qWait(3000);  // systemd answers after the first reading
        for (const client::Device &device : app.session.devices())
            if (device.kind == u"service" && device.name == u"polkit.service")
                return call("inspectService", device.id, device.name, u"polkit"_s);
    } else {
        app.open(what == u"drive" ? u"storage"_s : u"connected"_s);
        QTest::qWait(1500);
        for (const client::Device &device : app.session.devices()) {
            if (what == u"drive" && device.kind == u"drive-health")
                return call("inspectDrive", device.id.section(u':', 1), device.name);
            if (what == u"device" && device.kind == u"usb")
                return call("inspectDevice", device.id);
        }
    }
}

}  // namespace

int main(int argc, char **argv)
{
    const QApplication application(argc, argv);
    test::prepareApp();
    QStringList pages = QApplication::arguments().mid(2);
    const QDir folder(QApplication::arguments().value(1, u"."_s));
    if (pages.isEmpty()) {
        pages = kPages;
    } else if (pages.first() == u"part") {  // every PARTS-th page: several windows share the work
        const int part = pages.value(1).toInt(), parts = std::max(1, pages.value(2).toInt());
        pages.clear();
        for (int i = part; i < kPages.size(); i += parts)
            pages.append(kPages[i]);
    }

    test::AppWindow app;
    QQuickWindow *const window = app.window;
    if (window == nullptr)
        return EXIT_FAILURE;
    window->setMinimumSize({360, 400});
    QTest::qWait(5000);  // some history for the graphs

    for (const QString &page : std::as_const(pages)) {
        const QString size = page.contains(u'-') ? page.section(u'-', 0, 0) : QString(), name = page.section(u'-', -1).section(u'.', 0, 0);
        const int before = test::problems;
        window->resize(kSizes.value(size, {1250, 800}));
        if (QStringList{u"process"_s, u"service"_s, u"device"_s, u"drive"_s}.contains(name))
            inspect(app, name);
        else
            app.open(name, name == u"kernel" || name == u"cpu" || name == u"memory" ? QVariantMap{{u"tab"_s, page.section(u'.', 1).toInt()}} : QVariantMap());
        QTest::qWait(page == u"overview" ? 4000 : 1500);
        if (!window->grabWindow().save(folder.filePath(page + u".png"_s)))
            ++test::problems;
        if (test::problems != before)
            qWarning("^ on page %ls", qUtf16Printable(page));
    }
    qInfo("%lld pages, %d problems", qlonglong(pages.size()), test::problems);
    return test::problems == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
