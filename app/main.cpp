#include "about.h"
#include "client/admin_access.h"
#include "client/dbus_source.h"
#include "glyphs.h"
#include "offline.h"
#include "product.h"
#include "session.h"
#include "text_menu.h"

#include <KAboutData>
#include <KLocalizedQmlContext>
#include <KLocalizedString>
#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <cstdio>
#include <unistd.h>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    // A window that runs as root could change or delete everything through a mistake, and could not reach your desktop's
    // settings. Only the small helper runs as root, after a password.
    if (geteuid() == 0) {
        std::fputs("Start this app as yourself, without sudo. To see protected details, click \"Unlock\" in the app.\n", stderr);
        return EXIT_FAILURE;
    }
    // QApplication and this style let KDE's settings decide about colours, fonts, icons and the look of every control.
    QApplication app(argc, argv);
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
        QQuickStyle::setStyle(u"org.kde.desktop"_s);
    KLocalizedString::setApplicationDomain(TRANSLATION_DOMAIN);

    using namespace argussweep;
    KAboutData about = app::applicationAboutData();
    KAboutData::setApplicationData(about);
    QApplication::setWindowIcon(app::windowIcon());

    QCommandLineParser options;
    about.setupCommandLine(&options);
    options.addOption({u"page"_s, i18n("Open this page: overview, processes, services, cpu, memory ..."), u"name"_s, u"overview"_s});
    options.process(app);
    about.processCommandLine(&options);

    app::addGlyphs();
    client::DBusSource source(QDBusConnection::sessionBus());
    client::AdminAccess admin(QDBusConnection::systemBus());
    app::Session session(source, admin, KSharedConfig::openConfig(QString::fromLatin1(product::kConfigName)));

    app::Offline offline;  // longer than the engine that uses it
    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(&offline);
    KLocalization::setupLocalizedContext(&engine);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(EXIT_FAILURE); }, Qt::QueuedConnection);
    engine.setInitialProperties({{u"startPage"_s, options.value(u"page"_s)}});
    engine.loadFromModule("io.github.jithendiran.Argussweep", "Main");
    if (auto *const window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0)))
        new app::TextMenu(*window);  // belongs to the window
    return QApplication::exec();
}
