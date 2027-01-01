// app_states FOLDER: opens every menu, dialog, tab and list of the app, locked and unlocked, and saves a picture of
// each. Fails when QML reports anything, or when something cannot be found. run-app-tour.sh ... states starts it.
#include "app_window.h"

#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QJSValue>
#include <QTest>
#include <functional>

using namespace Qt::StringLiterals;
using namespace argussweep;

namespace {

constexpr int kSoon = 6000, kMovement = 450;  // menus and dialogs open with a short movement

// Every column heading on show says what its column is for, under the pointer.
void checkHeadings(const QQuickItem *from)
{
    if (!from->isVisible())
        return;
    if (from->property("alignLeft").isValid() && from->property("help").isValid() && from->property("help").toString().isEmpty()) {
        qWarning("a heading without an explanation: %ls", qUtf16Printable(from->property("text").toString()));
        ++test::problems;
    }
    const QList<QQuickItem *> children = from->childItems();
    for (const QQuickItem *child : children)
        checkHeadings(child);
}

class Visit {
public:
    explicit Visit(const QString &folder) : m_folder(folder)
    {
        if (app.window != nullptr)
            app.window->showFullScreen();  // a place in the window is then the same place on the screen
    }
    [[nodiscard]] bool ready() const { return app.window != nullptr && m_pointer.ready(); }

    QQuickItem *item(const QString &text, const char *property = "text") { return test::find(app.window->contentItem(), property, text); }
    // A process of another user, in an open group.
    QQuickItem *foreign()
    {
        QList<QQuickItem *> rows;
        test::findAll(app.window->contentItem(), u"processRow"_s, rows);
        // Not one in brackets: those are helpers that end again after a moment.
        const auto found = std::ranges::find_if(rows, [](const QQuickItem *row) {
            return !row->property("isGroup").toBool() && row->property("user").toString() == u"root" && !row->property("name").toString().startsWith(u'(');
        });
        return found == rows.end() ? nullptr : *found;
    }
    // A process of the user that Linux lets the user read.
    QQuickItem *own()
    {
        QList<QQuickItem *> rows;
        test::findAll(app.window->contentItem(), u"processRow"_s, rows);
        const auto found = std::ranges::find_if(rows, [](const QQuickItem *row) {
            const QString name = row->property("name").toString();
            return !row->property("isGroup").toBool() && row->property("mine").toBool() && QFileInfo(u"/proc/%1/fd"_s.arg(row->property("pid").toUInt())).isReadable()
                && !name.startsWith(u'(');
        });
        return found == rows.end() ? nullptr : *found;
    }
    QQuickItem *tab(const QString &text)
    {
        QList<QQuickItem *> tabs;
        test::findAll(app.window->contentItem(), u"panelTab"_s, tabs);
        const auto found = std::ranges::find_if(tabs, [&](const QQuickItem *tab) { return tab->property("text").toString() == text; });
        return found == tabs.end() ? nullptr : *found;
    }
    // Presses the control with this name in the QML.
    void press(const QString &objectName, Qt::MouseButton button = Qt::LeftButton) { click(objectName, "objectName", button); }
    // One of the choices above the list of services: the number behind the word is different on every computer.
    QQuickItem *choice(const QString &words)
    {
        QList<QQuickItem *> choices;
        test::findAll(app.window->contentItem(), u"serviceFilter"_s, choices);
        const auto found = std::ranges::find_if(choices, [&](const QQuickItem *each) { return each->property("text").toString().startsWith(words); });
        return found == choices.end() ? nullptr : *found;
    }
    // A row of the list of devices that is on the screen: a long list has rows below the window, where no click arrives.
    QQuickItem *deviceRow()
    {
        QList<QQuickItem *> rows;
        test::findAll(app.window->contentItem(), u"deviceRow"_s, rows);
        return rows.isEmpty() ? nullptr : rows.first();
    }
    // The row of a table with this name that is highest up.
    QQuickItem *row(const QString &name)
    {
        QList<QQuickItem *> rows;
        test::findAll(app.window->contentItem(), u"processRow"_s, rows);
        const auto found = std::ranges::find_if(rows, [&](const QQuickItem *row) { return name.isEmpty() || row->property("name").toString() == name; });
        return found == rows.end() ? nullptr : *found;
    }
    bool click(const std::function<QQuickItem *()> &wanted, const QString &what, Qt::MouseButton button = Qt::LeftButton)
    {
        if (!QTest::qWaitFor([&] { return wanted() != nullptr; }, kSoon)) {
            qWarning("not found: %ls", qUtf16Printable(what));
            ++test::problems;
            return false;
        }
        QTest::qWait(kMovement);
        if (QQuickItem *const target = wanted())
            m_pointer.click(target->mapToScene({target->width() / 2, target->height() / 2}).toPoint(), button);
        QTest::qWait(kMovement);
        return true;
    }
    bool click(const QString &text, const char *property = "text", Qt::MouseButton button = Qt::LeftButton)
    {
        return click([=, this] { return item(text, property); }, text, button);
    }
    void choose(const QString &entry)
    {
        if (test::clickMenu(entry, kSoon, &m_pointer))
            return QTest::qWait(kMovement);
        qWarning("not in the menu: %ls", qUtf16Printable(entry));
        ++test::problems;
    }
    // With the menu that is open, which is a window of its own.
    void screen(const QString &name)
    {
        QTest::qWait(kMovement);
        if (QApplication::activePopupWidget() == nullptr || !test::screenPicture(m_folder.filePath(name + u".png"_s))) {
            qWarning("no menu, or no picture of it: %ls", qUtf16Printable(name));
            ++test::problems;
        }
        ++pictures;
    }
    void escape()
    {
        QTest::keyClick(app.window, Qt::Key_Escape);
        QTest::qWait(kMovement);
    }
    void open(const QString &page, int settle = 1600, const QVariantMap &options = {})
    {
        app.open(page, options);
        QTest::qWait(settle);
    }
    void picture(const QString &name)
    {
        QTest::qWait(150);
        checkHeadings(app.window->contentItem());
        if (!app.window->grabWindow().save(m_folder.filePath(name + u".png"_s)))
            ++test::problems;
        ++pictures;
    }
    // To the end of the page: what is below the window belongs to the visit too.
    void pictureToTheEnd(const QString &name)
    {
        picture(name);
        const QObject *const page = app.page();
        auto *const view = page == nullptr ? nullptr : page->property("flickable").value<QQuickItem *>();
        if (view == nullptr)
            return;
        const double height = view->height(), last = view->property("contentHeight").toDouble() - height;
        for (int part = 2; view->property("contentY").toDouble() + 1 < last && part < 9; ++part) {
            view->setProperty("contentY", std::min(last, view->property("contentY").toDouble() + height * 0.85));
            QTest::qWait(200);
            picture(name + u"-%1"_s.arg(part));
        }
    }

    test::AppWindow app;
    int pictures = 0;

private:
    test::RealPointer m_pointer;
    QDir m_folder;
};

// Every tab of the panel of a process, once.
void visitDetails(Visit &visit, const QString &state)
{
    for (const QString &tab : {u"All open"_s, u"Network"_s, u"Threads"_s, u"Limits"_s, u"Variables"_s}) {
        visit.click([&] { return visit.tab(tab); }, tab);
        QTest::qWait(700);
        visit.picture(state + u"-tab-"_s + tab.toLower());
        if (tab == u"Variables" && visit.item(u"Show"_s) != nullptr) {
            visit.click(u"Show"_s);
            visit.picture(state + u"-variables-shown"_s);
        }
    }
    visit.click([&] { return visit.tab(u"Details"_s); }, u"Details"_s);
}

// The process table: searched, sorted, opened, with its menu and its panel.
void visitProcesses(Visit &visit)
{
    visit.open(u"processes"_s, 2500);
    visit.click([&] { return visit.row(u"Background services"_s); }, u"group"_s);
    visit.picture(u"group-open"_s);
    visit.click([&] { return visit.foreign(); }, u"process of root"_s);
    QTest::qWait(700);
    visit.picture(u"locked-details"_s);
    visitDetails(visit, u"locked"_s);
    // One of yours: the lists have something to show.
    visit.click([&] { return visit.own(); }, u"process of yours"_s);
    QTest::qWait(700);
    visit.picture(u"own-details"_s);
    visitDetails(visit, u"own"_s);
    visit.press(u"closeInspector"_s);
    visit.click([&] { return visit.foreign(); }, u"process"_s, Qt::RightButton);
    visit.screen(u"process-menu"_s);
    visit.choose(u"Priority"_s);
    visit.screen(u"process-menu-priority"_s);
    test::closeMenu();
    visit.click([&] { return visit.foreign(); }, u"process"_s, Qt::RightButton);
    visit.choose(u"Processor threads…"_s);
    visit.picture(u"dialog-threads"_s);
    visit.escape();
    visit.click([&] { return visit.foreign(); }, u"process"_s, Qt::RightButton);
    visit.choose(u"Force quit…"_s);
    visit.picture(u"dialog-force-quit"_s);
    visit.escape();
    visit.press(u"processFilter"_s);
    visit.picture(u"filter-list"_s);
    visit.escape();
    visit.press(u"columnsButton"_s);
    visit.screen(u"columns-menu"_s);
    test::closeMenu();
    visit.click(u"Name, process ID or user"_s, "placeholderText", Qt::RightButton);
    visit.screen(u"text-menu"_s);
    test::closeMenu();
    visit.press(u"groupApps"_s);
    visit.picture(u"not-grouped"_s);
    visit.press(u"groupApps"_s);
    visit.app.session.settings()->setColumnTotals(true);
    visit.picture(u"totals"_s);
    visit.app.session.settings()->setColumnTotals(false);
    visit.click([&] { return visit.row(u"Background services"_s); }, u"group"_s);
}

// The services: their menu, the question before stopping one, and the panel.
void visitServices(Visit &visit)
{
    visit.open(u"services"_s, 2500);
    for (const auto &[words, name] : {std::pair(u"Failed "_s, u"failed"_s), std::pair(u"All "_s, u"all"_s), std::pair(u"Running "_s, u"running"_s)}) {
        visit.click([&] { return visit.choice(words); }, words);
        visit.picture(u"services-"_s + name);
    }
    visit.press(u"serviceRow"_s, Qt::RightButton);
    visit.screen(u"service-menu"_s);
    visit.choose(u"Restart…"_s);
    visit.picture(u"service-question"_s);
    visit.escape();
    visit.press(u"serviceRow"_s);
    QTest::qWait(700);
    visit.picture(u"service-details"_s);
    visit.press(u"closeInspector"_s);
}

// The window itself, and the pages that are about no part of the computer.
void visitWindow(Visit &visit)
{
    visit.open(u"overview"_s, 2500);
    visit.pictureToTheEnd(u"overview"_s);
    visit.press(u"collapseSidebar"_s);
    visit.picture(u"sidebar-icons"_s);
    visit.press(u"collapseSidebar"_s);
    visit.press(u"hardwareHeading"_s);
    visit.picture(u"sidebar-folded"_s);
    visit.press(u"hardwareHeading"_s);
    visit.open(u"settings"_s, 700);
    visit.pictureToTheEnd(u"settings"_s);
    visit.open(u"overview"_s, 300);
    visit.open(u"settings"_s, 700);
    visit.press(u"interval"_s);
    visit.picture(u"settings-list"_s);
    visit.escape();
    visit.open(u"about"_s, 700);
    visit.picture(u"about"_s);
    visit.open(u"connected"_s, 2500);
    visit.click([&] { return visit.deviceRow(); }, u"deviceRow"_s);
    visit.picture(u"device-details"_s);
    visit.press(u"closeInspector"_s);
}

// Every hardware page with its tabs, for each device that can be chosen.
void visitDevices(Visit &visit, const QString &state)
{
    const auto *const hardware = visit.app.engine.singletonInstance<QObject *>("io.github.jithendiran.Argussweep", "Hardware");
    const QVariantMap pages = hardware == nullptr ? QVariantMap() : hardware->property("pages").value<QJSValue>().toVariant().toMap();
    if (pages.isEmpty())
        ++test::problems;
    for (auto page = pages.cbegin(); page != pages.cend(); ++page) {
        const QVariantMap about = page->toMap();
        const int tabs = std::max(1, int(about.value(u"tabs"_s).toList().size()));
        for (int tab = 0; tab < tabs; ++tab) {
            const QString name = u"%1-%2"_s.arg(state, page.key()) + (tabs > 1 ? u".%1"_s.arg(tab) : QString());
            visit.open(page.key(), tab == 0 ? 2500 : 900, tabs > 1 ? QVariantMap{{u"tab"_s, tab}} : QVariantMap());
            visit.pictureToTheEnd(name);
        }
        // Each device that can be chosen on the page. The first one is already seen.
        const QStringList kinds = about.value(u"kinds"_s).toStringList();
        const QString first = visit.app.page()->property("deviceId").toString();
        QStringList others;
        const QList<client::Device> devices = visit.app.session.devices();
        for (const client::Device &device : devices)
            if (kinds.contains(device.kind) && device.id != first && !about.value(u"noPicker"_s).toBool())
                others.append(device.id);
        for (int i = 0; i < others.size(); ++i) {
            visit.open(u"overview"_s, 200);  // a new page starts at its top
            visit.open(page.key(), 1200, {{u"device"_s, others[i]}});
            visit.pictureToTheEnd(u"%1-%2-device%3"_s.arg(state, page.key()).arg(i + 2));
        }
    }
}

}  // namespace

int main(int argc, char **argv)
{
    const QApplication application(argc, argv);
    test::prepareApp();
    const QStringList arguments = QApplication::arguments();
    const QStringList parts = arguments.mid(2);
    const auto wanted = [&](const QString &part) { return parts.isEmpty() || parts.contains(part); };
    Visit visit(arguments.value(1, u"."_s));
    if (!visit.ready() || !QTest::qWaitForWindowExposed(visit.app.window))
        return EXIT_FAILURE;

    if (wanted(u"processes"_s))
        visitProcesses(visit);
    if (wanted(u"services"_s))
        visitServices(visit);
    if (wanted(u"window"_s))
        visitWindow(visit);
    if (wanted(u"devices"_s))
        visitDevices(visit, u"locked"_s);
    if (wanted(u"unlock"_s)) {
        visit.open(u"processes"_s, 1500);
        visit.press(u"accessButton"_s);
        QTest::qWait(3500);  // the first list from the helper has no speeds yet
        const QString answer = qEnvironmentVariable("ADMIN");
        visit.picture(visit.app.admin.unlocked() ? u"unlocked-processes"_s : u"not-unlocked-"_s + answer);
        if (visit.app.admin.unlocked() != (answer == u"allow")) {
            qWarning("the answer was \"%ls\", but the details are %s", qUtf16Printable(answer), visit.app.admin.unlocked() ? "unlocked" : "locked");
            ++test::problems;
        }
        if (visit.app.admin.unlocked()) {
            visit.click([&] { return visit.row(u"Background services"_s); }, u"group"_s);
            QTest::qWait(500);
            visit.picture(u"unlocked-group"_s);
            visit.click([&] { return visit.foreign(); }, u"process of root"_s);
            QTest::qWait(700);
            visit.picture(u"unlocked-details"_s);
            visitDetails(visit, u"unlocked"_s);
            visit.press(u"closeInspector"_s);
            visitDevices(visit, u"unlocked"_s);
            visit.open(u"processes"_s, 2500);
            visit.press(u"accessButton"_s);
            QTest::qWait(1500);
            visit.picture(u"locked-again"_s);
            if (visit.app.admin.unlocked())
                ++test::problems;
        }
    }
    qInfo("%d pictures, %d problems", visit.pictures, test::problems);
    return test::problems == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
