// The real app with the real service, for tests. Counts everything QML complains about.
#pragma once
#include "client/dbus_source.h"
#include "about.h"
#include "glyphs.h"
#include "offline.h"
#include "session.h"
#include "text_menu.h"
#include "real_pointer.h"

#include <KLocalizedQmlContext>
#include <KLocalizedString>
#include <QApplication>
#include <QMenu>
#include <QTest>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryFile>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>

namespace argussweep::test {

inline int problems = 0;
inline QtMessageHandler printMessage = nullptr;

// Counts warnings of our own QML files: any is a fault. Everything is still printed.
inline void countProblems(QtMsgType type, const QMessageLogContext &context, const QString &text)
{
    // Kirigami itself makes pages before it places them, and Qt remarks on that for every app.
    const bool harmless = text.contains(u"was not placed in the graphics scene");
    if (type != QtDebugMsg && type != QtInfoMsg && text.contains(u"io/github/jithendiran/Argussweep") && !harmless)
        ++problems;
    printMessage(type, context, text);
}

// What the real main() does before it makes the window.
inline void prepareApp()
{
    printMessage = qInstallMessageHandler(countProblems);
    QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    KLocalizedString::setApplicationDomain(TRANSLATION_DOMAIN);
    KAboutData::setApplicationData(app::applicationAboutData());
    QApplication::setWindowIcon(app::windowIcon());
}

// The first item one can see whose property has this text.
inline QQuickItem *find(QQuickItem *from, const char *property, const QString &text)
{
    if (!from->isVisible())
        return nullptr;
    if (from->property(property).toString() == text && from->width() > 0 && from->height() > 0)
        return from;
    // The last child is drawn on top: menus and dialogs come before the page behind them.
    const QList<QQuickItem *> children = from->childItems();
    for (auto child = children.rbegin(); child != children.rend(); ++child)
        if (QQuickItem *const found = find(*child, property, text))
            return found;
    return nullptr;
}

// The one highest up on screen: a list also keeps some items just outside its view.
inline void findAll(QQuickItem *from, const QString &name, QList<QQuickItem *> &found)
{
    if (!from->isVisible())
        return;
    if (from->objectName() == name && from->width() > 0 && from->height() > 0 && from->mapToScene({}).y() >= 0 && (from->window() == nullptr || from->mapToScene({}).y() + from->height() <= from->window()->height()))
        found.append(from);
    const QList<QQuickItem *> children = from->childItems();
    for (QQuickItem *child : children)
        findAll(child, name, found);
}

// An entry of the desktop's menu that is open now, or nullptr. Of the smaller menu when that is open.
inline QAction *menuEntry(const QString &text)
{
    const auto *const menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    if (menu == nullptr)
        return nullptr;
    const QList<QAction *> entries = menu->actions();
    const auto found = std::ranges::find_if(entries, [&](const QAction *entry) { return entry->isVisible() && entry->text().remove(u'&') == text; });
    return found == entries.end() ? nullptr : *found;
}

// The whole invisible screen, as the desktop shows it: also menus, which have windows of their own, and the blur.
inline bool screenPicture(const QString &path)
{
    QTemporaryFile raw;
    if (!raw.open())
        return false;
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/org/kde/KWin/ScreenShot2"),
                                                       QStringLiteral("org.kde.KWin.ScreenShot2"), QStringLiteral("CaptureWorkspace"));
    call << QVariantMap() << QVariant::fromValue(QDBusUnixFileDescriptor(raw.handle()));
    const QDBusReply<QVariantMap> reply = QDBusConnection::sessionBus().call(call, QDBus::BlockWithGui);
    if (!reply.isValid()) {
        qWarning("no picture of the screen: %ls", qUtf16Printable(reply.error().message()));
        return false;
    }
    const QVariantMap about = reply.value();
    const qsizetype stride = about.value(QStringLiteral("stride")).toInt(), height = about.value(QStringLiteral("height")).toInt();
    if (!QTest::qWaitFor([&] { return raw.size() >= stride * height; }, 5000))
        return false;
    raw.seek(0);
    const QByteArray data = raw.readAll();
    return QImage(reinterpret_cast<const uchar *>(data.constData()), about.value(QStringLiteral("width")).toInt(), int(height), stride,
                  QImage::Format(about.value(QStringLiteral("format")).toInt()))
        .save(path);
}

// With the mouse, as a person does it: with `pointer` through the desktop, which also proves that the menu is where it says.
inline bool clickMenu(const QString &text, int timeout, RealPointer *pointer = nullptr)
{
    if (!QTest::qWaitFor([&] { return menuEntry(text) != nullptr; }, timeout))
        return false;
    QTest::qWait(250);
    auto *const menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    QAction *const entry = menuEntry(text);
    if (menu == nullptr || entry == nullptr)
        return false;
    const QPoint place = menu->actionGeometry(entry).center();
    if (pointer != nullptr)
        pointer->click(menu->mapToGlobal(place));
    else
        QTest::mouseClick(menu, Qt::LeftButton, {}, place);
    return true;
}

// Closes the open menus, the smaller ones first.
inline void closeMenu()
{
    while (QWidget *const menu = QApplication::activePopupWidget()) {
        menu->close();
        QTest::qWait(250);
    }
}

class AppWindow {
public:
    AppWindow()
    {
        app::addGlyphs();
        if (!qEnvironmentVariableIsSet("ALLOW_INTERNET"))  // to see that the test finds it
            engine.setNetworkAccessManagerFactory(&offline);
        KLocalization::setupLocalizedContext(&engine);
        engine.loadFromModule("io.github.jithendiran.Argussweep", "Main");
        window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
        if (window == nullptr)
            return;
        window->resize(1250, 800);
        new app::TextMenu(*window);  // belongs to the window
    }
    // Opens a page. `options`: properties of the page, such as {tab: 1}.
    void open(const QString &page, const QVariantMap &options = {})
    {
        QMetaObject::invokeMethod(window, "open", page, QVariant(options));
    }
    // The open page.
    [[nodiscard]] QQuickItem *page() const { return window->property("pageItem").value<QQuickItem *>(); }
    // Opens the details of a process, as a click on its row does.
    void inspect(quint32 pid)
    {
        const auto &all = source.processes();
        const auto found = std::ranges::find_if(all, [pid](const client::Process &process) { return process.key.pid == pid; });
        if (found != all.cend())
            QMetaObject::invokeMethod(window, "inspectProcess", QVariant(QVariantMap{{QStringLiteral("pid"), found->key.pid}, {QStringLiteral("start"), QString::number(found->key.start)},
                                      {QStringLiteral("name"), found->name}, {QStringLiteral("mine"), true}, {QStringLiteral("user"), QStringLiteral("you")}}));
    }

    client::DBusSource source{QDBusConnection::sessionBus()};
    client::AdminAccess admin{QDBusConnection::systemBus()};
    app::Session session{source, admin, KSharedConfig::openConfig(QStringLiteral("argussweep-tourrc"))};
    app::Offline offline;
    QQmlApplicationEngine engine;
    QQuickWindow *window = nullptr;
};

}  // namespace argussweep::test
