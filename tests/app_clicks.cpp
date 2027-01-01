// Uses the real app with real clicks and keys, on a harmless process started for this test.
// The tests are in groups that can run side by side; inside a group each may go on where the one before it ended.
//     app_clicks              all of them          app_clicks group 2      one group, counted from 0
//     app_clicks NAME...      only these
#include "app_window.h"
#include "notification_server.h"

#include <KIconLoader>
#include <QJSValue>
#include <QProcess>
#include <QQuickItem>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <csignal>
#include <sched.h>
#include <sys/resource.h>
#include <unistd.h>

using namespace Qt::StringLiterals;
using namespace argussweep;
using test::find, test::findAll;

namespace {

constexpr int kSoon = 5000;
// Its own name, so that tests can run side by side. At most 15 letters: Linux keeps no more.
const QString kTarget = u"clicks-%1"_s.arg(::getpid());

}  // namespace

class AppClicks : public QObject {
    Q_OBJECT
    std::unique_ptr<test::AppWindow> m_app;
    QTemporaryDir m_folder;
    QProcess m_target;
    test::NotificationServer m_desktop;

    qsizetype m_readings = 0;  // how often the service sent new values

    static bool anyValueEndsWith(QQuickItem *from, const QString &end)
    {
        if (from->isVisible() && from->property("value").typeId() == QMetaType::QString && from->property("value").toString().endsWith(end))
            return true;
        const QList<QQuickItem *> children = from->childItems();
        return std::ranges::any_of(children, [&](QQuickItem *child) { return anyValueEndsWith(child, end); });
    }
    bool valueEndsWith(const QString &end) const { return anyValueEndsWith(m_app->window->contentItem(), end); }

    QQuickItem *item(const QString &text, const char *property = "text") { return find(m_app->window->contentItem(), property, text); }
    QQuickItem *row() { return item(kTarget, "name"); }  // not by "text": the search field has the same text
    QQuickItem *topmost(const QString &name)
    {
        QList<QQuickItem *> found;
        findAll(m_app->window->contentItem(), name, found);
        const auto first = std::ranges::min_element(found, {}, [](const QQuickItem *item) { return item->mapToScene({}).y(); });
        return first == found.end() ? nullptr : *first;
    }
    void click(QQuickItem *item, Qt::MouseButton button = Qt::LeftButton)
    {
        QVERIFY(item != nullptr);
        QTest::mouseClick(m_app->window, button, {}, item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
    }
    QQuickItem *named(const char *objectName) { return item(QLatin1StringView(objectName), "objectName"); }
    // The entry of a page in the list at the side. Not by its text: tables have some of the same words.
    QQuickItem *entry(const QString &page)
    {
        QList<QQuickItem *> entries;
        findAll(m_app->window->contentItem(), u"sidebarEntry"_s, entries);
        const auto found = std::ranges::find_if(entries, [&](const QQuickItem *each) { return each->property("page").toString() == page; });
        return found == entries.end() ? nullptr : *found;
    }
    // Scrolls the page until the item is in the window, as a person with a wheel does.
    void reveal(QQuickItem *wanted)
    {
        QVERIFY(wanted != nullptr);
        auto *const view = m_app->page()->property("flickable").value<QQuickItem *>();
        QVERIFY(view != nullptr);
        const double last = std::max(0.0, view->property("contentHeight").toDouble() - view->height());
        view->setProperty("contentY", std::clamp(view->property("contentY").toDouble() + wanted->mapToItem(view, QPointF()).y() - 40, 0.0, last));
        QTest::qWait(200);
    }
    // Whether a dialog of the window has come to rest: while it still opens, a click misses its buttons.
    bool isOpen(const char *dialog)
    {
        const QObject *const found = m_app->window->property(dialog).value<QObject *>();
        return found != nullptr && found->property("opened").toBool();
    }
    // Whether the last dialog has gone: while it fades out it still takes the clicks meant for the page.
    bool nothingOpen()
    {
        const QList<QQuickItem *> layers = m_app->window->contentItem()->childItems();
        return std::ranges::none_of(layers, [](const QQuickItem *layer) {
            const QList<QQuickItem *> dialogs = layer->inherits("QQuickOverlay") ? layer->childItems() : QList<QQuickItem *>();
            return std::ranges::any_of(dialogs, [](const QQuickItem *dialog) { return dialog->isVisible() && dialog->width() > 0; });
        });
    }
    // Chooses an entry of a list that opens below its field.
    void pick(const char *objectName, const QString &entry)
    {
        QQuickItem *const field = named(objectName);
        QVERIFY2(field != nullptr, objectName);
        reveal(field);
        click(field);
        const QObject *const popup = field->property("popup").value<QObject *>();
        QVERIFY(popup != nullptr);
        QTRY_VERIFY2_WITH_TIMEOUT(popup->property("opened").toBool() && item(entry) != nullptr, qPrintable(entry), kSoon);
        QTest::qWait(200);
        click(item(entry));
        QTRY_VERIFY_WITH_TIMEOUT(!popup->property("visible").toBool(), kSoon);
    }
    void type(const QString &text)
    {
        for (const QChar letter : text)
            QTest::keyClick(m_app->window, letter.toLatin1());
    }
    // Texts on screen that Qt would read as a small web page.
    static QStringList readAsMarkup(const QQuickItem *from)
    {
        QStringList found;
        if (!from->isVisible())
            return found;
        const QString text = from->property("text").toString();
        if (from->inherits("QQuickText") && from->property("textFormat").toInt() != Qt::PlainText && Qt::mightBeRichText(text))
            found.append(text);
        const QList<QQuickItem *> children = from->childItems();
        for (const QQuickItem *child : children)
            found += readAsMarkup(child);
        return found;
    }
    QStringList allPages()
    {
        const auto *const hardware = m_app->engine.singletonInstance<QObject *>("io.github.jithendiran.Argussweep", "Hardware");
        QStringList pages = hardware == nullptr ? QStringList() : hardware->property("pages").value<QJSValue>().toVariant().toMap().keys();
        return pages << u"overview"_s << u"processes"_s << u"services"_s << u"connected"_s << u"settings"_s << u"about"_s;
    }
    void startTarget()
    {
        if (m_target.state() == QProcess::Running)
            return;
        m_target.start(m_folder.filePath(kTarget), {u"300"_s});
        QVERIFY(m_target.waitForStarted());
    }
    char targetState() const
    {
        QFile file(u"/proc/%1/stat"_s.arg(m_target.processId()));
        const QByteArray line = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        const qsizetype name = line.lastIndexOf(") ");
        return name < 0 ? 0 : line[name + 2];
    }
    void picture(const char *name) { m_app->window->grabWindow().save(qEnvironmentVariable("PICTURES", u"."_s) + u"/click-"_s + QLatin1StringView(name) + u".png"_s); }

private Q_SLOTS:
    void initTestCase()
    {
        const QString program = m_folder.filePath(kTarget);
        QVERIFY(QFile::copy(u"/usr/bin/sleep"_s, program));
        startTarget();
        QVERIFY(m_desktop.start());
        m_app = std::make_unique<test::AppWindow>();
        QVERIFY(m_app->window != nullptr);
        connect(&m_app->source, &client::MonitorSource::devicesChanged, this, [this] { ++m_readings; });
        QVERIFY(QTest::qWaitForWindowExposed(m_app->window));
    }
    void init() { QTest::failOnWarning(QRegularExpression(u"io/github/jithendiran/Argussweep.*(Error|Unable to assign)"_s)); }  // a mistake in our QML
    void cleanup()
    {
        if (QTest::currentTestFailed())
            picture(QTest::currentTestFunction());
    }
    void cleanupTestCase()
    {
        m_target.kill();
        m_target.waitForFinished();
        m_app.reset();
        QCOMPARE(test::problems, 0);
    }

    void ourDrawingsSurviveAnotherIconTheme()
    {
        QVERIFY(QIcon::hasThemeIcon(u"argussweep_lock"_s));
        QSignalSpy changed(KIconLoader::global(), &KIconLoader::iconChanged);
        KIconLoader::emitChange(KIconLoader::Desktop);  // what System Settings does when the user picks another theme
        QTRY_VERIFY_WITH_TIMEOUT(!changed.isEmpty(), kSoon);
        QVERIFY(!KIconLoader::global()->iconPath(u"argussweep_lock"_s, KIconLoader::Desktop, true).isEmpty());
    }
    // With the desktop's own tools, as System Settings does it, while the app is open.
    void theAppFollowsANewTheme()
    {
        const auto change = [](const QString &program, const QStringList &arguments) {
            const QString found = QStandardPaths::findExecutable(program, {u"/usr/bin"_s, u"/usr/lib/x86_64-linux-gnu/libexec"_s, u"/usr/libexec"_s});
            return !found.isEmpty() && QProcess::execute(found, arguments) == 0;
        };
        const auto brightness = [this] { return m_app->window->grabWindow().pixelColor(5, m_app->window->height() / 2).lightnessF(); };
        const auto title = [this] {  // the words themselves, not the button they are on
            const QList<QQuickItem *> texts = item(u"Overview"_s)->findChildren<QQuickItem *>();
            const auto found = std::ranges::find_if(texts, [](const QQuickItem *text) { return text->inherits("QQuickText") && text->property("text").toString() == u"Overview"; });
            return found == texts.end() ? item(u"Overview"_s) : *found;
        };
        for (const auto &[scheme, dark] : {std::pair(u"BreezeLight"_s, false), std::pair(u"BreezeDark"_s, true), std::pair(u"BreezeLight"_s, false)}) {
            QVERIFY(change(u"plasma-apply-colorscheme"_s, {scheme}));
            QTRY_VERIFY2_WITH_TIMEOUT(dark ? brightness() < 0.3 : brightness() > 0.7, qPrintable(scheme), kSoon);
            // The words are readable on it, and the menus have the same colours.
            QTRY_VERIFY_WITH_TIMEOUT((title()->property("color").value<QColor>().lightnessF() > 0.5F) == dark, kSoon);
            QTRY_VERIFY_WITH_TIMEOUT((QMenu().palette().window().color().lightnessF() < 0.5F) == dark, kSoon);
            QTest::qWait(700);
            picture(dark ? "theme-dark" : "theme-light");
            m_app->open(u"processes"_s);
            QTRY_VERIFY_WITH_TIMEOUT(named("columnsButton") != nullptr, kSoon);
            const auto popupHasTheme = [dark] {
                const auto *const popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                return popup != nullptr && (popup->palette().window().color().lightnessF() < 0.5F) == dark
                       && (popup->palette().windowText().color().lightnessF() > 0.5F) == dark;
            };
            click(named("columnsButton"));
            QTRY_VERIFY_WITH_TIMEOUT(popupHasTheme(), kSoon);
            test::closeMenu();
            click(item(u"Name, process ID or user"_s, "placeholderText"), Qt::RightButton);
            QTRY_VERIFY_WITH_TIMEOUT(popupHasTheme(), kSoon);
            test::closeMenu();
            m_app->open(u"overview"_s);
            QTRY_VERIFY_WITH_TIMEOUT(item(u"Overview"_s) != nullptr, kSoon);
        }
        QSignalSpy icons(KIconLoader::global(), &KIconLoader::iconChanged);
        QVERIFY(change(u"plasma-changeicons"_s, {u"breeze"_s}));
        QTRY_VERIFY_WITH_TIMEOUT(!icons.isEmpty(), kSoon);
        QTRY_COMPARE_WITH_TIMEOUT(QIcon::themeName(), u"breeze"_s, kSoon);
        QVERIFY(QIcon::hasThemeIcon(u"argussweep_lock"_s));
        QCOMPARE(m_app->session.themedIcon(u"object-locked"_s, u"argussweep_lock"_s), u"object-locked"_s);
        QTest::qWait(700);
        picture("theme-icons");
        // A larger font: rows and buttons grow with it.
        const double height = title()->implicitHeight();
        QVERIFY(change(u"kwriteconfig6"_s, {u"--file"_s, u"kdeglobals"_s, u"--group"_s, u"General"_s, u"--key"_s, u"font"_s, u"--notify"_s, u"Noto Sans,14,-1,5,400,0,0,0,0,0,0,0,0,0,0,1"_s}));
        auto fonts = QDBusMessage::createSignal(u"/KDEPlatformTheme"_s, u"org.kde.KDEPlatformTheme"_s, u"refreshFonts"_s);
        QVERIFY(QDBusConnection::sessionBus().send(fonts));
        QTRY_VERIFY_WITH_TIMEOUT(title()->implicitHeight() > height * 1.2, kSoon);
        QTest::qWait(700);
        picture("theme-font");
        QVERIFY(change(u"kwriteconfig6"_s, {u"--file"_s, u"kdeglobals"_s, u"--group"_s, u"General"_s, u"--key"_s, u"font"_s, u"--delete"_s, u"--notify"_s}));
        QVERIFY(QDBusConnection::sessionBus().send(fonts));
        QTRY_VERIFY_WITH_TIMEOUT(title()->implicitHeight() < height * 1.2, kSoon);
        QVERIFY(change(u"plasma-apply-colorscheme"_s, {u"BreezeDark"_s}));
        QTRY_VERIFY_WITH_TIMEOUT(brightness() < 0.3, kSoon);
    }
    // A new theme must not end the app, whatever page is open. Kirigami walks through its list of coloured items to tell
    // each about the new colour; an item that is made or deleted by that colour changes the list under its feet.
    // tour-session.sh fills freed memory with rubbish, so that such a mistake shows at once and not once in a while.
    void everyPageSurvivesANewTheme()
    {
        const QString program = QStandardPaths::findExecutable(u"plasma-apply-colorscheme"_s, {u"/usr/bin"_s});
        const QStringList pages = allPages();
        QVERIFY(pages.size() > 10);
        for (const QString &page : pages) {
            m_app->open(page);
            QTest::qWait(400);
            for (const auto &[scheme, dark] : {std::pair(u"BreezeLight"_s, false), std::pair(u"BreezeDark"_s, true)}) {
                QCOMPARE(QProcess::execute(program, {scheme}), 0);
                QTRY_VERIFY2_WITH_TIMEOUT((QGuiApplication::palette().window().color().lightnessF() < 0.5F) == dark, qPrintable(page + u' ' + scheme), kSoon);
                QTest::qWait(150);
            }
        }
        m_app->open(u"overview"_s);
    }

    void settingsAreTakenAtOnce()
    {
        auto *const settings = m_app->session.settings();
        click(entry(u"settings"_s));
        QTRY_VERIFY_WITH_TIMEOUT(named("historySeconds") != nullptr, kSoon);
        pick("historySeconds", u"2 minutes"_s);
        QCOMPARE(settings->historySeconds(), 120);
        pick("historySeconds", u"1 minute"_s);
        QCOMPARE(settings->historySeconds(), 60);
        pick("interval", u"Half a second"_s);
        QCOMPARE(settings->intervalMs(), 500);
        pick("interval", u"2 seconds"_s);
        QCOMPARE(settings->intervalMs(), 2000);
        pick("interval", u"1 second"_s);
        QCOMPARE(settings->intervalMs(), 1000);
        reveal(named("columnTotalsSwitch"));
        click(named("columnTotalsSwitch"));
        QVERIFY(settings->columnTotals());
        click(entry(u"processes"_s));
        QTRY_VERIFY_WITH_TIMEOUT(named("columnTotals") != nullptr && item(u"Total"_s) != nullptr, kSoon);
        picture("column-totals");
        settings->setColumnTotals(false);
        QTRY_VERIFY_WITH_TIMEOUT(named("columnTotals") == nullptr, kSoon);
        // The time until protected details lock is only of interest while they are open.
        click(entry(u"settings"_s));
        QTRY_VERIFY_WITH_TIMEOUT(named("historySeconds") != nullptr, kSoon);
        QVERIFY(named("lockMinutes") == nullptr);
        m_app->open(u"overview"_s);
    }
    // The list of pages: only icons, the hardware folded away, and an entry for each page.
    void theSidebarLeadsEverywhere()
    {
        auto *const settings = m_app->session.settings();
        QTRY_VERIFY_WITH_TIMEOUT(named("hardwareHeading") != nullptr, kSoon);
        click(named("hardwareHeading"));
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Connected devices"_s) == nullptr, kSoon);
        QVERIFY(settings->hardwareFolded());
        click(named("hardwareHeading"));
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Connected devices"_s) != nullptr, kSoon);
        click(named("collapseSidebar"));
        QTRY_VERIFY_WITH_TIMEOUT(settings->sidebarCollapsed(), kSoon);
        QTest::qWait(300);
        picture("sidebar-icons");
        QList<QQuickItem *> entries;
        findAll(m_app->window->contentItem(), u"sidebarEntry"_s, entries);
        QVERIFY(entries.size() >= 8);
        QSet<QString> opened;
        for (QQuickItem *const entry : std::as_const(entries)) {
            const QString page = entry->property("page").toString();
            const QString before = m_app->window->property("currentPage").toString();
            click(entry);
            if (page == u"about") {  // a popup: the page under it stays
                QTRY_VERIFY_WITH_TIMEOUT(item(u"Report a problem"_s) != nullptr, kSoon);
                QCOMPARE(m_app->window->property("currentPage").toString(), before);
                QTest::keyClick(m_app->window, Qt::Key_Escape);
                QTRY_VERIFY_WITH_TIMEOUT(item(u"Report a problem"_s) == nullptr, kSoon);
            } else {
                QTRY_COMPARE_WITH_TIMEOUT(m_app->window->property("currentPage").toString(), page, kSoon);
            }
            QVERIFY(m_app->page() != nullptr);
            opened.insert(page);
        }
        QCOMPARE(opened.size(), entries.size());
        click(named("collapseSidebar"));
        QTRY_VERIFY_WITH_TIMEOUT(!settings->sidebarCollapsed(), kSoon);
        m_app->open(u"overview"_s);
        QTest::qWait(300);
    }
    // An app in the overview leads to its processes; a tile leads to the page of that part.
    void theOverviewLeadsToTheDetails()
    {
        m_app->open(u"overview"_s);
        QTRY_VERIFY_WITH_TIMEOUT(topmost(u"tile"_s) != nullptr, kSoon);
        click(topmost(u"tile"_s));
        QTRY_VERIFY_WITH_TIMEOUT(m_app->window->property("currentPage").toString() == u"cpu", kSoon);
        m_app->open(u"overview"_s);
        QTRY_VERIFY_WITH_TIMEOUT(topmost(u"topApp"_s) != nullptr, kSoon);
        QTest::qWait(500);
        QQuickItem *const app = topmost(u"topApp"_s);
        const QString name = app->property("name").toString();
        click(app);
        QTRY_COMPARE_WITH_TIMEOUT(m_app->window->property("currentPage").toString(), u"processes"_s, kSoon);
        QCOMPARE(named("tableFilter")->property("text").toString(), name);
        QTest::keyClick(m_app->window, Qt::Key_Escape);
        m_app->open(u"overview"_s);
    }
    // The installed program itself, started with each page. All at once: they also take the keyboard from each other,
    // and the colours of a window change with that.
    void theAppStartsOnEveryPage()
    {
        const QStringList pages = allPages();
        std::vector<std::unique_ptr<QProcess>> apps;
        for (const QString &page : pages) {
            apps.push_back(std::make_unique<QProcess>());
            apps.back()->setProcessChannelMode(QProcess::ForwardedChannels);
            apps.back()->start(qEnvironmentVariable("BUILD") + u"/app/argussweep"_s, {u"--page"_s, page});
            QTest::qWait(600);  // each has the keyboard for a moment
        }
        QTest::qWait(3000);
        QStringList ended;
        for (size_t i = 0; i < apps.size(); ++i)
            if (apps[i]->state() != QProcess::Running)
                ended.append(pages.at(qsizetype(i)));
        for (const auto &app : apps) {
            app->terminate();
            if (!app->waitForFinished(kSoon))
                app->kill();
        }
        QVERIFY2(ended.isEmpty(), qPrintable(ended.join(u' ')));
    }
    // Programs, drives and USB devices choose their own names. One that looks like a web page must stay text: shown as
    // a page it could look like a part of this app, or load a picture from the internet and so tell someone about you.
    void namesAreOnlyText()
    {
        const QString name = u"<font size=7>evil"_s;
        QProcess program;
        // "exec -a": the name under which the program runs. The kernel's own short name is the start of it.
        const QString copy = m_folder.filePath(name.left(15));
        QVERIFY(QFile::copy(u"/usr/bin/sleep"_s, copy));
        program.start(u"/bin/bash"_s, {u"-c"_s, u"exec -a \"$1\" \"$2\" 300"_s, u"bash"_s, name, copy});
        QVERIFY(program.waitForStarted());
        click(entry(u"processes"_s));
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Name, process ID or user"_s, "placeholderText") != nullptr, kSoon);
        type(u"evil"_s);
        const auto evil = [&] { return item(name, "name"); };
        QTRY_VERIFY_WITH_TIMEOUT(evil() != nullptr, 2 * kSoon);
        QTest::qWait(300);
        click(evil());  // the details beside the list
        QTRY_VERIFY_WITH_TIMEOUT(named("closeInspector") != nullptr, kSoon);
        QTest::qWait(700);
        QCOMPARE(readAsMarkup(m_app->window->contentItem()), QStringList());
        picture("evil-name");
        click(evil(), Qt::RightButton);
        QVERIFY(test::clickMenu(u"Force quit…"_s, kSoon));  // the question has the name in its title
        QTest::qWait(700);
        QCOMPARE(readAsMarkup(m_app->window->contentItem()), QStringList());
        picture("evil-question");
        QTest::keyClick(m_app->window, Qt::Key_Escape);
        QTest::qWait(500);
        click(evil(), Qt::RightButton);
        QVERIFY(test::clickMenu(u"Processor threads…"_s, kSoon));
        QTest::qWait(700);
        QCOMPARE(readAsMarkup(m_app->window->contentItem()), QStringList());
        picture("evil-threads");
        QTest::keyClick(m_app->window, Qt::Key_Escape);
        program.kill();
        program.waitForFinished();
        QTest::qWait(500);
        click(named("closeInspector"));
        QMetaObject::invokeMethod(item(u"Name, process ID or user"_s, "placeholderText"), "clear");
    }
    void thePagesCannotReachTheInternet()
    {
        QTcpServer web;
        QVERIFY(web.listen(QHostAddress::LocalHost));
        int visits = 0;
        connect(&web, &QTcpServer::newConnection, this, [&] { ++visits; });
        QQmlComponent component(&m_app->engine);
        component.setData("import QtQuick; Text { text: '<img src=\"http://127.0.0.1:" + QByteArray::number(web.serverPort()) + "/x.png\">'; textFormat: Text.StyledText }", {});
        const std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page != nullptr, qPrintable(component.errorString()));
        qobject_cast<QQuickItem *>(page.get())->setParentItem(m_app->window->contentItem());
        QTest::qWait(1000);
        QCOMPARE(visits, 0);
    }
    void searchAndOpenAProcess()
    {
        click(entry(u"processes"_s));
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Name, process ID or user"_s, "placeholderText") != nullptr, kSoon);
        type(kTarget);  // without a click on the search field
        QCOMPARE(item(u"Name, process ID or user"_s, "placeholderText")->property("text").toString(), kTarget);
        QTRY_VERIFY_WITH_TIMEOUT(row() != nullptr, kSoon);
        QTRY_VERIFY_WITH_TIMEOUT(named("processCount")->property("text").toString().startsWith(u"1 process"), kSoon);
        QTest::qWait(300);  // the rows move to their new places in the next frame
        click(row());
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Process %1 · %2"_s.arg(m_target.processId()).arg(qEnvironmentVariable("USER"))) != nullptr, kSoon);
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Fair share of memory"_s) != nullptr, kSoon);
        picture("details");
        click(item(u"All open"_s));
        QTRY_VERIFY_WITH_TIMEOUT(item(u"None right now"_s) == nullptr, kSoon);
        picture("files");
        click(named("closeInspector"));
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Fair share of memory"_s) == nullptr, kSoon);
    }
    void pauseContinueForceQuit()
    {
        const auto choose = [this](const QString &entry) {
            click(row(), Qt::RightButton);
            QVERIFY(test::clickMenu(entry, kSoon));
        };
        choose(u"Pause"_s);
        QTRY_COMPARE_WITH_TIMEOUT(targetState(), 'T', kSoon);
        QTRY_COMPARE_WITH_TIMEOUT(m_desktop.titles.value(0), u"Paused "_s + kTarget, kSoon);  // told by the desktop, not in the window
        QTRY_VERIFY_WITH_TIMEOUT(item(kTarget + u" (paused)"_s) != nullptr, kSoon);
        picture("paused");
        QTest::qWait(300);  // the rows move to their new places in the next frame
        click(item(kTarget + u" (paused)"_s), Qt::RightButton);
        QVERIFY(test::clickMenu(u"Continue"_s, kSoon));
        QTRY_COMPARE_WITH_TIMEOUT(targetState(), 'S', kSoon);
        QTRY_VERIFY_WITH_TIMEOUT(item(kTarget + u" (paused)"_s) == nullptr, kSoon);
        choose(u"Force quit…"_s);
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Force quit %1?"_s.arg(kTarget)) != nullptr && isOpen("forceQuitDialog"), kSoon);
        picture("force-quit");
        QCOMPARE(m_target.state(), QProcess::Running);  // nothing happens before the answer
        click(item(u"Force quit"_s));
        QTRY_COMPARE_WITH_TIMEOUT(m_target.state(), QProcess::NotRunning, kSoon);
    }
    // A paused program cannot close. The desktop offers "Force quit…", and the app still asks before it does it.
    void forceQuitFromTheNotification()
    {
        startTarget();
        QTRY_VERIFY_WITH_TIMEOUT(row() != nullptr, kSoon);
        QCOMPARE(::kill(pid_t(m_target.processId()), SIGSTOP), 0);
        QTRY_VERIFY_WITH_TIMEOUT(item(kTarget + u" (paused)"_s) != nullptr, kSoon);
        QTest::qWait(300);
        click(item(kTarget + u" (paused)"_s), Qt::RightButton);
        QVERIFY(test::clickMenu(u"Quit"_s, kSoon));
        QTRY_COMPARE_WITH_TIMEOUT(m_desktop.titles.value(m_desktop.titles.size() - 1), kTarget + u" has not closed yet"_s, 3 * kSoon);
        const qsizetype action = m_desktop.lastActions.indexOf(u"Force quit…"_s);
        QVERIFY(action > 0);
        Q_EMIT m_desktop.ActionInvoked(m_desktop.last, m_desktop.lastActions[action - 1]);
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Force quit %1?"_s.arg(kTarget)) != nullptr && isOpen("forceQuitDialog"), kSoon);
        QCOMPARE(m_target.state(), QProcess::Running);
        click(item(u"Force quit"_s));
        QTRY_COMPARE_WITH_TIMEOUT(m_target.state(), QProcess::NotRunning, kSoon);
        QTRY_VERIFY_WITH_TIMEOUT(nothingOpen(), kSoon);
    }
    void priorityThreadsAndQuit()
    {
        startTarget();
        const auto pid = pid_t(m_target.processId());
        // By its number: the row of the program that was just ended has the same name and is still there for a moment.
        QTRY_VERIFY_WITH_TIMEOUT(item(QString::number(pid), "pid") != nullptr, kSoon);
        QTest::qWait(300);
        const auto menu = [this](const QString &entry) {
            click(row(), Qt::RightButton);
            QVERIFY(test::clickMenu(entry, kSoon));
        };
        menu(u"Priority"_s);
        QTRY_VERIFY_WITH_TIMEOUT(test::menuEntry(u"Low"_s) != nullptr, kSoon);
        QVERIFY(test::menuEntry(u"Normal"_s)->isChecked());  // what it has now
        QVERIFY(!test::menuEntry(u"Low"_s)->isChecked());
        QVERIFY(test::clickMenu(u"Low"_s, kSoon));
        QTRY_COMPARE_WITH_TIMEOUT(getpriority(PRIO_PROCESS, id_t(pid)), 10, kSoon);
        QTest::qWait(300);

        cpu_set_t allowed;
        QCOMPARE(sched_getaffinity(pid, sizeof allowed, &allowed), 0);
        int first = 0;
        while (!CPU_ISSET(first, &allowed))
            ++first;
        menu(u"Processor threads…"_s);
        QTRY_VERIFY_WITH_TIMEOUT(item(u"0-3"_s, "placeholderText") != nullptr, kSoon);
        QTest::qWait(300);
        type(QString::number(first));
        picture("threads");
        QTest::keyClick(m_app->window, Qt::Key_Return);
        const auto threads = [pid] {
            cpu_set_t now;
            return sched_getaffinity(pid, sizeof now, &now) == 0 ? CPU_COUNT(&now) : -1;
        };
        QTRY_COMPARE_WITH_TIMEOUT(threads(), 1, kSoon);
        QTRY_VERIFY_WITH_TIMEOUT(nothingOpen(), kSoon);

        menu(u"Quit"_s);
        QTRY_COMPARE_WITH_TIMEOUT(m_target.state(), QProcess::NotRunning, kSoon);
    }
    void typingIsForTheDialog()
    {
        QQuickItem *const search = item(u"Name, process ID or user"_s, "placeholderText");
        QMetaObject::invokeMethod(search, "clear");
        click(entry(u"services"_s));
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Name or description"_s, "placeholderText") != nullptr, kSoon);
        type(u"dbus"_s);
        QCOMPARE(item(u"Name or description"_s, "placeholderText")->property("text").toString(), u"dbus"_s);
        QTest::keyClick(m_app->window, Qt::Key_Escape);
        QCOMPARE(item(u"Name or description"_s, "placeholderText")->property("text").toString(), QString());
        // A question is open: letters are not for the page behind it.
        QTRY_VERIFY_WITH_TIMEOUT(topmost(u"serviceRow"_s) != nullptr, kSoon);
        QMetaObject::invokeMethod(m_app->window, "changeService", u"nothing.service"_s, u"user"_s, u"stop"_s);
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Stop nothing?"_s) != nullptr && isOpen("serviceDialog"), kSoon);
        type(u"x"_s);
        QCOMPARE(item(u"Name or description"_s, "placeholderText")->property("text").toString(), QString());
        QTest::keyClick(m_app->window, Qt::Key_Escape);
        QTRY_VERIFY_WITH_TIMEOUT(nothingOpen(), kSoon);
        click(entry(u"processes"_s));
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Name, process ID or user"_s, "placeholderText") != nullptr, kSoon);
    }
    void collectionsHaveNoActions()
    {
        QQuickItem *const search = item(u"Name, process ID or user"_s, "placeholderText");
        QMetaObject::invokeMethod(search, "clear");
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Background services"_s, "name") != nullptr, kSoon);
        click(item(u"Background services"_s, "name"), Qt::RightButton);
        QTRY_VERIFY_WITH_TIMEOUT(test::menuEntry(u"Many unrelated processes. Open the group and choose one."_s) != nullptr, kSoon);
        QVERIFY(test::menuEntry(u"Force quit…"_s) == nullptr);
        test::closeMenu();
    }
    void textFieldsHaveTheDesktopsMenu()
    {
        QQuickItem *const search = item(u"Name, process ID or user"_s, "placeholderText");
        type(u"abc"_s);
        click(search, Qt::RightButton);
        QTRY_VERIFY_WITH_TIMEOUT(test::menuEntry(u"Select all"_s) != nullptr, kSoon);
        QVERIFY(!test::menuEntry(u"Cut"_s)->isEnabled());  // nothing is selected
        QVERIFY(test::clickMenu(u"Select all"_s, kSoon));
        QTRY_COMPARE_WITH_TIMEOUT(search->property("selectedText").toString(), u"abc"_s, kSoon);
        QTest::qWait(300);
        QTest::keyClick(m_app->window, Qt::Key_Menu);
        QVERIFY(test::clickMenu(u"Cut"_s, kSoon));
        QTRY_COMPARE_WITH_TIMEOUT(search->property("text").toString(), QString(), kSoon);
    }
    void theFilterSaysWhatIsShown()
    {
        const auto rows = [this] { return named("processList")->property("count").toInt(); };
        const auto shown = [this] { return named("processFilter")->property("displayText").toString(); };
        QCOMPARE(shown(), u"All processes"_s);
        pick("processFilter", u"Only the Linux kernel"_s);
        QTRY_COMPARE_WITH_TIMEOUT(rows(), 1, kSoon);
        QCOMPARE(shown(), u"Only the Linux kernel"_s);
        pick("processFilter", u"All processes"_s);
        QTRY_VERIFY_WITH_TIMEOUT(rows() > 1, kSoon);
    }
    void columnsAreChosenAndResized()
    {
        auto *const settings = m_app->session.settings();
        const auto headings = [this] { return item(u"columnHeadings"_s, "objectName"); };
        const auto heading = [headings](const QString &text) { return test::find(headings(), "text", text); };
        QTRY_VERIFY_WITH_TIMEOUT(headings() != nullptr, kSoon);
        click(headings(), Qt::RightButton);
        QTRY_VERIFY_WITH_TIMEOUT(test::menuEntry(u"State"_s) != nullptr, kSoon);
        QVERIFY(!test::menuEntry(u"State"_s)->isChecked());
        QVERIFY(test::menuEntry(u"Processor"_s)->isChecked());
        QVERIFY(test::clickMenu(u"State"_s, kSoon));
        QTRY_VERIFY_WITH_TIMEOUT(heading(u"State"_s) != nullptr, kSoon);
        QVERIFY(settings->columns().value(u"processes"_s).toStringList().contains(u"state"_s));
        QTRY_VERIFY_WITH_TIMEOUT(nothingOpen(), kSoon);
        m_app->window->grabWindow();  // the new headings get their places when the window is drawn

        // The line right of a heading is dragged to the right: that column gets wider.
        const qreal width = heading(u"Memory"_s)->width();
        const auto sorted = item(u"processList"_s, "objectName")->property("model").value<QObject *>()->property("sortColumn");
        QQuickItem *const handle = test::find(heading(u"Memory"_s), "objectName", u"columnHandle"_s);
        QVERIFY(handle != nullptr);
        const QPoint from = handle->mapToScene({handle->width() / 2, handle->height() / 2}).toPoint();
        QTest::mousePress(m_app->window, Qt::LeftButton, {}, from);
        QTest::mouseMove(m_app->window, from + QPoint(20, 0));
        QTest::mouseMove(m_app->window, from + QPoint(40, 0));
        QTest::mouseRelease(m_app->window, Qt::LeftButton, {}, from + QPoint(40, 0));
        QTRY_COMPARE_WITH_TIMEOUT(settings->columnWidths().value(u"processes/memory"_s).toInt(), qRound(width) + 40, kSoon);
        QTRY_COMPARE_WITH_TIMEOUT(qRound(heading(u"Memory"_s)->width()), qRound(width) + 40, kSoon);
        QCOMPARE(item(u"processList"_s, "objectName")->property("model").value<QObject *>()->property("sortColumn"), sorted);
        picture("columns");

        // The names have a line of their own, and no other column changes with it.
        m_app->window->grabWindow();
        const qreal names = heading(u"Name"_s)->width(), memory = heading(u"Memory"_s)->width();
        QQuickItem *const edge = test::find(heading(u"Name"_s), "objectName", u"columnHandle"_s);
        QVERIFY(edge != nullptr);
        const QPoint at = edge->mapToScene({edge->width() / 2, edge->height() / 2}).toPoint();
        QTest::mousePress(m_app->window, Qt::LeftButton, {}, at);
        QTest::mouseMove(m_app->window, at - QPoint(15, 0));
        QTest::mouseMove(m_app->window, at - QPoint(30, 0));
        QTest::mouseRelease(m_app->window, Qt::LeftButton, {}, at - QPoint(30, 0));
        QTRY_COMPARE_WITH_TIMEOUT(settings->columnWidths().value(u"processes/name"_s).toInt(), qRound(names) - 30, kSoon);
        QTRY_COMPARE_WITH_TIMEOUT(qRound(heading(u"Name"_s)->width()), qRound(names) - 30, kSoon);
        QCOMPARE(qRound(heading(u"Memory"_s)->width()), qRound(memory));
        picture("columns-name");

        click(headings(), Qt::RightButton);
        QVERIFY(test::clickMenu(u"As many as fit, as at the start"_s, kSoon));
        QTRY_VERIFY_WITH_TIMEOUT(heading(u"State"_s) == nullptr, kSoon);
        QVERIFY(settings->columns().isEmpty());
        QVERIFY(settings->columnWidths().isEmpty());
        QTest::qWait(300);
    }
    // The health card's button opens all a drive says about itself.
    // With the columns the app chose itself, every line follows the pointer to the end, and what one line was given
    // stays when the next one is dragged. No column leaves the table because another one got wider.
    void everyLineOfTheStartingColumnsCanBeDragged()
    {
        auto *const settings = m_app->session.settings();
        const auto headings = [this] { return item(u"columnHeadings"_s, "objectName"); };
        const auto handles = [headings] {
            QList<QQuickItem *> found;
            findAll(headings(), u"columnHandle"_s, found);
            std::ranges::sort(found, {}, [](const QQuickItem *each) { return each->mapToScene({}).x(); });
            return found;
        };
        m_app->window->resize(1250, 800);
        QTRY_VERIFY_WITH_TIMEOUT(headings() != nullptr && handles().size() >= 4, kSoon);
        QVERIFY(settings->columns().isEmpty() && settings->columnWidths().isEmpty());
        m_app->window->grabWindow();
        const qsizetype count = handles().size();

        // One line, in small steps as a hand does it. Gives the width the column had and the one it has now.
        const auto drag = [&](qsizetype at, int by) {
            m_app->window->grabWindow();
            const QPointer<QQuickItem> handle = handles().value(at);
            QVERIFY(handle != nullptr);
            const QString column = handle->property("column").toString(), key = u"processes/"_s + column;
            const int before = qRound(handle->property("current").toReal());
            const QPoint from = handle->mapToScene({handle->width() / 2, handle->height() / 2}).toPoint();
            QTest::mousePress(m_app->window, Qt::LeftButton, {}, from);
            for (int step = 1; step <= 10; ++step) {
                QTest::mouseMove(m_app->window, from + QPoint(by * step / 10, 0));
                QTest::qWait(20);
                QVERIFY2(handle != nullptr, qPrintable(u"the line of \"%1\" was replaced while it was dragged"_s.arg(column)));
            }
            QTest::mouseRelease(m_app->window, Qt::LeftButton, {}, from + QPoint(by, 0));
            QTRY_COMPARE_WITH_TIMEOUT(settings->columnWidths().value(key).toInt(), before + by, kSoon);
            QTRY_VERIFY_WITH_TIMEOUT(handles().size() == count, kSoon);
            QTRY_COMPARE_WITH_TIMEOUT(qRound(handles().value(at)->property("current").toReal()), before + by, kSoon);
        };
        drag(1, 30);
        const QVariantMap first = settings->columnWidths();
        drag(2, 30);
        for (auto kept = first.cbegin(); kept != first.cend(); ++kept)
            QCOMPARE(settings->columnWidths().value(kept.key()), kept.value());
        drag(3, -25);
        // The table is now wider than the window: the last lines are reached by scrolling to its end.
        QQuickItem *const list = item(u"processList"_s, "objectName");
        const auto end = [list] { return list->property("contentWidth").toReal() - list->width(); };
        const auto scrollTo = [&](qreal x) { list->setProperty("contentX", x); QTest::qWait(100); };
        QVERIFY(end() > 0);
        scrollTo(end());
        drag(count - 1, 40);
        picture("columns-many");
        // Narrower while at the end: the table must not be left standing past its end.
        scrollTo(end());
        drag(count - 1, -60);
        QTRY_VERIFY_WITH_TIMEOUT(list->property("contentX").toReal() <= std::max(-list->property("leftMargin").toReal(), end()) + 1, kSoon);
        scrollTo(-list->property("leftMargin").toReal());
        drag(0, -20);
        drag(2, -15);

        click(headings(), Qt::RightButton);
        QVERIFY(test::clickMenu(u"As many as fit, as at the start"_s, kSoon));
        QTRY_VERIFY_WITH_TIMEOUT(settings->columnWidths().isEmpty(), kSoon);
        QTRY_VERIFY_WITH_TIMEOUT(nothingOpen(), kSoon);
    }
    void aDriveSaysMore()
    {
        const QSize before = m_app->window->size();
        m_app->window->resize(1300, 1600);  // the card without scrolling
        click(entry(u"storage"_s));
        const bool reported = QTest::qWaitFor([this] { return item(u"All values…"_s) != nullptr; }, 4000);
        if (reported) {
            reveal(item(u"All values…"_s));
            click(item(u"All values…"_s));
            QTRY_VERIFY_WITH_TIMEOUT(named("closeInspector") != nullptr, kSoon);
            QTRY_VERIFY_WITH_TIMEOUT(item(u"Powered on"_s, "label") != nullptr, kSoon);
            QTest::qWait(300);
            picture("drive");
            if (QQuickItem *const table = named("driveTable")) {  // the makers' table, folded at first
                QVERIFY(!table->property("open").toBool());
                click(find(table, "objectName", u"fold"_s));
                QTRY_VERIFY_WITH_TIMEOUT(table->property("open").toBool(), kSoon);
                QTest::qWait(300);
                picture("drive-table");
            }
            click(named("closeInspector"));
            QTRY_VERIFY_WITH_TIMEOUT(named("closeInspector") == nullptr, kSoon);
            // What is open at the side belongs to one drive: choosing another one closes it.
            const auto *const box = named("devicePicker");
            if (box != nullptr && box->property("count").toInt() > 1) {
                reveal(item(u"All values…"_s));
                click(item(u"All values…"_s));
                QTRY_VERIFY_WITH_TIMEOUT(named("closeInspector") != nullptr, kSoon);
                const QString other = named("devicePicker")->property("model").value<QAbstractItemModel *>()->index(1, 0).data().toString();
                pick("devicePicker", other);
                QTRY_VERIFY_WITH_TIMEOUT(named("closeInspector") == nullptr, kSoon);
            }
        }
        m_app->window->resize(before);
        click(entry(u"processes"_s));  // the next test starts here
        QTRY_VERIFY_WITH_TIMEOUT(item(u"processList"_s, "objectName") != nullptr, kSoon);
        QTest::qWait(300);
        if (!reported)
            QSKIP("this computer's drives report nothing about their health");
    }
    // No tool may hide in a "more" menu, and the search moves into a row of its own.
    void aNarrowWindowKeepsEveryTool()
    {
        const QSize before = m_app->window->size();
        m_app->window->resize(420, 760);
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Name, process ID or user"_s, "placeholderText") != nullptr, kSoon);
        QTest::qWait(500);
        picture("narrow");
        for (const char *const tool : {"groupApps", "columnsButton", "processFilter", "accessButton"}) {
            QQuickItem *const there = named(tool);
            QVERIFY2(there != nullptr, tool);
            QVERIFY2(there->mapToScene({there->width(), 0}).x() <= m_app->window->width(), tool);
        }
        // The list of pages is behind a button now.
        QVERIFY(named("sidebarEntry") == nullptr);
        click(item(u"Menu"_s));
        QTRY_VERIFY_WITH_TIMEOUT(named("sidebarEntry") != nullptr, kSoon);
        QTest::qWait(400);
        picture("narrow-menu");
        QTest::keyClick(m_app->window, Qt::Key_Escape);
        QTRY_VERIFY_WITH_TIMEOUT(named("sidebarEntry") == nullptr, kSoon);
        type(u"kthreadd"_s);
        QTRY_COMPARE_WITH_TIMEOUT(item(u"Name, process ID or user"_s, "placeholderText")->property("text").toString(), u"kthreadd"_s, kSoon);
        m_app->window->resize(before);  // the words stay
        QTest::qWait(500);
        QTRY_COMPARE_WITH_TIMEOUT(item(u"Name, process ID or user"_s, "placeholderText")->property("text").toString(), u"kthreadd"_s, kSoon);
        QTest::keyClick(m_app->window, Qt::Key_Escape);
    }
    // Behind a hidden window the hardware is still read, so that no graph gets a hole.
    void aHiddenWindowKeepsItsGraphs()
    {
        m_app->window->hide();
        QTRY_VERIFY_WITH_TIMEOUT(!m_app->session.windowVisible(), kSoon);
        const qsizetype readings = m_readings;
        QTRY_VERIFY_WITH_TIMEOUT(m_readings > readings + 1, kSoon);
        m_app->window->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_app->window));
        QTest::qWait(500);
    }
    // Never confirmed: these are the real services of this computer.
    void stoppingAServiceIsAskedFirst()
    {
        click(entry(u"services"_s));
        QTRY_VERIFY_WITH_TIMEOUT(topmost(u"serviceRow"_s) != nullptr, kSoon);
        QTest::qWait(500);
        click(topmost(u"serviceRow"_s), Qt::RightButton);
        QVERIFY(test::clickMenu(u"Stop…"_s, kSoon));
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Stop"_s) != nullptr && isOpen("serviceDialog"), kSoon);
        picture("stop-service");
        QTest::keyClick(m_app->window, Qt::Key_Escape);
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Stop"_s) == nullptr && nothingOpen(), kSoon);
        // The details of the same service, and the same question from there.
        const QString name = topmost(u"serviceRow"_s)->property("title").toString();
        click(topmost(u"serviceRow"_s));
        QTRY_COMPARE_WITH_TIMEOUT(named("inspectorTitle") == nullptr ? QString() : named("inspectorTitle")->property("text").toString(), name, kSoon);
        QTRY_VERIFY_WITH_TIMEOUT(named("service-restart") != nullptr, kSoon);
        QTest::qWait(300);
        picture("service-details");
        click(named("service-restart"));
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Restart"_s) != nullptr && isOpen("serviceDialog"), kSoon);
        QTest::keyClick(m_app->window, Qt::Key_Escape);
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Restart"_s) == nullptr && nothingOpen(), kSoon);
        click(named("closeInspector"));
        QTRY_VERIFY_WITH_TIMEOUT(named("inspectorTitle") == nullptr, kSoon);
    }
    void aConnectedDeviceShowsWhatIsKnown()
    {
        m_app->window->resize(1250, 800);
        click(entry(u"connected"_s));
        QTRY_VERIFY_WITH_TIMEOUT(topmost(u"deviceRow"_s) != nullptr, kSoon);
        QTest::qWait(1000);
        QQuickItem *const device = topmost(u"deviceRow"_s);
        const QString name = device->property("name").toString();
        click(device);
        QTRY_VERIFY_WITH_TIMEOUT(named("inspectorTitle") != nullptr, kSoon);
        QCOMPARE(named("inspectorTitle")->property("text").toString(), name);
        QTest::qWait(300);
        picture("device-details");
        QTest::keyClick(m_app->window, Qt::Key_Escape);  // or its button
        if (named("closeInspector") != nullptr)
            click(named("closeInspector"));
        QTRY_VERIFY_WITH_TIMEOUT(named("inspectorTitle") == nullptr, kSoon);
        type(u"no-such-device"_s);
        QTRY_VERIFY_WITH_TIMEOUT(topmost(u"deviceRow"_s) == nullptr, kSoon);
        QTest::keyClick(m_app->window, Qt::Key_Escape);
        QTRY_VERIFY_WITH_TIMEOUT(topmost(u"deviceRow"_s) != nullptr, kSoon);
    }
    void hardwareSearchKeepsTheTableInPlace()
    {
        m_app->window->resize(1250, 800);
        m_app->open(u"cpu"_s);
        const auto panel = [this] { return named("programsBlock"); };
        const auto filter = [this] { return item(u"tableFilter"_s, "objectName"); };
        QTRY_VERIFY_WITH_TIMEOUT(panel() != nullptr && filter() != nullptr, kSoon);
        QTest::qWait(2300);
        reveal(filter());
        const qreal height = panel()->height();
        const qreal top = panel()->mapToScene({}).y();
        filter()->setProperty("text", u"no-match-argussweep-test"_s);
        QTRY_VERIFY_WITH_TIMEOUT(item(u"No program matches the filter"_s) != nullptr, kSoon);
        QCOMPARE(panel()->height(), height);
        QCOMPARE(panel()->mapToScene({}).y(), top);
    }

    void aTableOnAHardwarePageOpensTheProcess()
    {
        m_app->window->resize(1900, 1000);
        click(entry(u"kernel"_s));
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Busiest kernel threads"_s) != nullptr, kSoon);
        QTest::qWait(1000);
        reveal(item(u"Busiest kernel threads"_s));
        QTRY_VERIFY_WITH_TIMEOUT(topmost(u"processRow"_s) != nullptr, kSoon);
        QTest::qWait(1500);  // the order settles with the first speeds
        // Not a "kworker": the kernel gives those a new name for every task.
        // Asked of the list itself: it also keeps retired rows for later use, which look like rows but are not drawn.
        const auto steady = [this]() -> QQuickItem * {
            QQuickItem *const list = topmost(u"processRow"_s)->parentItem()->parentItem();
            for (int i = 0; i < list->property("count").toInt(); ++i) {
                QQuickItem *each = nullptr;
                QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, each), i);
                if (each != nullptr && !each->property("name").toString().startsWith(u"kworker"))
                    return each;
            }
            return nullptr;
        };
        // From here on the rows must keep their places: the pointer is on the table.
        QTest::mouseMove(m_app->window, topmost(u"processRow"_s)->mapToScene({200, 10}).toPoint());
        QTest::qWait(1200);
        QQuickItem *const thread = steady();
        if (thread == nullptr)
            QSKIP("only kworkers are busy right now");
        const QString name = thread->property("name").toString();
        const QPoint aimed = thread->mapToScene({200, thread->height() / 2}).toPoint();
        QTest::mouseMove(m_app->window, aimed);
        QTest::qWait(3500);  // a person needs time to click, and new speeds arrive meanwhile
        QTest::mouseClick(m_app->window, Qt::LeftButton, {}, aimed);
        QTRY_VERIFY_WITH_TIMEOUT(named("closeInspector") != nullptr, kSoon);
        QVERIFY(item(u"Busiest kernel threads"_s) != nullptr);  // the details are beside it; the page did not change
        QTRY_COMPARE_WITH_TIMEOUT(named("inspectorTitle")->property("text").toString(), name, kSoon);
        const auto group = [this] { return item(u"At a glance"_s, "section"); };  // the heading of the group "Running for" is in
        QTRY_VERIFY_WITH_TIMEOUT(group() != nullptr && item(u"Running for"_s) != nullptr, kSoon);  // read after the details open
        QTest::qWait(300);
        picture("from-kernel-page");
        click(group());  // a group folds away and comes back
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Running for"_s) == nullptr, kSoon);
        click(group());
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Running for"_s) != nullptr, kSoon);
        click(named("closeInspector"));
        QTRY_VERIFY_WITH_TIMEOUT(named("inspectorTitle") == nullptr, kSoon);
        click(entry(u"processes"_s));  // the next test starts here
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Busiest kernel threads"_s) == nullptr, kSoon);
    }
    void aHardwareTableFiltersAndGroups()
    {
        startTarget();  // the test before this one ended it
        click(entry(u"cpu"_s));
        const auto filter = [this] { return item(u"tableFilter"_s, "objectName"); };
        const auto panel = [this] { return named("programsBlock"); };
        QTRY_VERIFY_WITH_TIMEOUT(filter() != nullptr, kSoon);
        QTest::qWait(500);
        type(kTarget);  // without a click on the filter field
        QCOMPARE(filter()->property("text").toString(), kTarget);
        reveal(filter());
        click(named("groupApps"));  // it is pressed at the start
        QVERIFY(!m_app->session.settings()->grouped());
        QTRY_VERIFY_WITH_TIMEOUT(row() != nullptr, kSoon);  // one process is one row
        picture("table-filtered");
        click(named("groupApps"));
        QVERIFY(m_app->session.settings()->grouped());
        click(filter());
        QTest::keyClick(m_app->window, Qt::Key_Escape);
        QTRY_COMPARE_WITH_TIMEOUT(filter()->property("text").toString(), QString(), kSoon);

        // Each drive has its own list.
        click(entry(u"storage"_s));
        QTRY_VERIFY_WITH_TIMEOUT(item(u"Programs with files open on this drive"_s) != nullptr, kSoon);
        QTRY_VERIFY_WITH_TIMEOUT(!m_app->page()->property("deviceId").toString().isEmpty(), kSoon);
        int drives = 0;
        const QList<client::Device> devices = m_app->session.devices();  // a copy: new readings arrive while we wait
        for (const client::Device &device : devices) {
            if (device.kind != u"disk")
                continue;
            ++drives;
            if (named("devicePicker") != nullptr)  // not there with only one drive
                pick("devicePicker", device.name);
            QTRY_COMPARE_WITH_TIMEOUT(m_app->page()->property("deviceId").toString(), device.id, kSoon);
            // The drive made of memory holds the swap: programs have no files there, and a note says so.
            const bool memory = device.id.startsWith(u"disk:zram");
            QTRY_COMPARE_WITH_TIMEOUT(panel() == nullptr, memory, kSoon);
            QVERIFY(!memory || item(u"Compressed swap"_s) != nullptr);
            QTest::qWait(300);
            picture(qPrintable(u"drive-%1"_s.arg(drives)));
        }
        QCOMPARE(drives, std::ranges::count(devices, u"disk"_s, &client::Device::kind));
        QVERIFY(drives > 0);
    }
    void unitsFollowTheSettings()
    {
        using Settings = app::Settings;
        click(entry(u"settings"_s));
        const QByteArray network = "choice" + QByteArray::number(int(Settings::NetworkSpeedUnit)), temperature = "choice" + QByteArray::number(int(Settings::Temperature));
        QTRY_VERIFY_WITH_TIMEOUT(named(network) != nullptr, kSoon);
        pick(network, u"Always MB/s"_s);
        QCOMPARE(m_app->session.settings()->units().networkSpeed.unit, client::DataUnit::Decimal);
        QCOMPARE(named(network)->property("displayText").toString(), u"Always MB/s"_s);
        picture("units");
        pick(temperature, u"Kelvin · K"_s);
        click(entry(u"overview"_s));
        QTRY_VERIFY_WITH_TIMEOUT(valueEndsWith(u" MB/s"_s), kSoon);
        click(entry(u"settings"_s));
        QTRY_VERIFY_WITH_TIMEOUT(named(network) != nullptr, kSoon);
        pick(network, u"Automatic · kbit/s, Mbit/s, Gbit/s"_s);
        QCOMPARE(m_app->session.settings()->units().networkSpeed.unit, client::DataUnit::Bits);
        pick(temperature, u"Celsius · °C"_s);
        QCOMPARE(m_app->session.settings()->units().temperature, client::TemperatureUnit::Celsius);
    }
};

// The tests of one group: from its first one to the first one of the next group.
static QStringList testsOfGroup(int wanted)
{
    static const QByteArrayList starts{"ourDrawingsSurviveAnotherIconTheme", "settingsAreTakenAtOnce", "searchAndOpenAProcess", "aDriveSaysMore"};
    static const QByteArrayList prepare{"initTestCase", "init", "cleanup", "cleanupTestCase"};
    const QMetaObject &all = AppClicks::staticMetaObject;
    QStringList names;
    int group = -1;
    for (int i = all.methodOffset(); i < all.methodCount(); ++i) {
        const QByteArray name = all.method(i).name();
        if (prepare.contains(name))
            continue;
        if (starts.contains(name))
            ++group;
        if (group == wanted)
            names.append(QString::fromLatin1(name));
    }
    return names;
}

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    test::prepareApp();
    QStringList arguments = QApplication::arguments();
    if (arguments.value(1) == u"group") {
        const QStringList tests = testsOfGroup(arguments.value(2).toInt());
        if (tests.isEmpty())
            return EXIT_FAILURE;
        arguments = arguments.first(1) + tests;
    }
    AppClicks clicks;
    return QTest::qExec(&clicks, arguments);
}
#include "app_clicks.moc"
