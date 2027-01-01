// app_steady FOLDER [PART PARTS]: proves that new readings change numbers and nothing else. Opens every page and tab of the real app,
// lets readings arrive, and fails when an item was made anew, a part of the page moved, or an amount was wrapped or cut. It also
// fails when a page or tab jumps after it was opened: its parts must stand in its first frame where they stand later.
// run-app-tour.sh BUILD PICTURES steady 0 2 starts the first half of the pages, and steady 1 2 the others.
#include "app_window.h"

#include <QDir>
#include <QPointer>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace argussweep;

namespace {

constexpr int kSettleReadings = 4;  // the first ones fill the page: speeds need two of them
constexpr int kReadings = 4;        // during which nothing may be made or moved

// One item as it was before new readings arrived.
struct Kept {
    QPointer<QQuickItem> item;
    QString what;   // for the message
    QRectF place;   // only of the parts of the page
    bool part = false;
};

// Rows of a list come and go with programs and devices: they are looked at apart.
bool isList(const QQuickItem *item) { return item->inherits("QQuickListView"); }

// How a message names an item: its class, object name and text.
QString describe(const QQuickItem *item)
{
    QString text = QString::fromLatin1(item->metaObject()->className()).section(u"_QML"_s, 0, 0);
    if (!item->objectName().isEmpty())
        text += u" \""_s + item->objectName() + u'"';
    const QString shown = item->property("text").toString();
    return shown.isEmpty() ? text : text + u" \""_s + shown.left(40) + u'"';
}

// Everything the page is made of, without the rows of its lists.
void collect(QQuickItem *from, QList<Kept> &all)
{
    if (!from->isVisible())
        return;
    static const QStringList parts{u"tile"_s, u"topApps"_s, u"programsBlock"_s, u"deviceTable"_s, u"columnHeadings"_s, u"fold"_s, u"pageTab"_s};
    const bool part = parts.contains(from->objectName()) || from->objectName().endsWith(u"Block"_s);
    all.append({from, describe(from), part ? from->mapRectToScene(from->boundingRect()) : QRectF(), part});
    if (isList(from))
        return;
    const QList<QQuickItem *> children = from->childItems();
    for (QQuickItem *const child : children)
        collect(child, all);
}

// Every visible list below an item, without looking inside the lists.
void lists(QQuickItem *from, QList<QQuickItem *> &found)
{
    if (!from->isVisible())
        return;
    if (isList(from))
        found.append(from);
    const QList<QQuickItem *> children = from->childItems();
    for (QQuickItem *const child : children)
        lists(child, found);
}

// Amounts that must stand on one line and be readable to the end.
void amounts(QQuickItem *from, QStringList &wrong)
{
    if (!from->isVisible())
        return;
    const QString name = from->objectName();
    if ((name == u"topAppValue" || name == u"rate" || name == u"bigValue") && (from->property("lineCount").toInt() > 1 || from->property("truncated").toBool()))
        wrong.append(describe(from));
    const QList<QQuickItem *> children = from->childItems();
    for (QQuickItem *const child : children)
        amounts(child, wrong);
}

class Steady {
public:
    explicit Steady(const QString &folder) : m_folder(folder)
    {
        QObject::connect(&app.source, &client::MonitorSource::devicesChanged, &app.source, [this] { ++m_readings; });
    }
    test::AppWindow app;
    int failures = 0, pages = 0, items = 0;
    int part = 0, parts = 1;  // only every `parts`th page

    void look(const QString &page, const QVariantMap &options, int width, int height)
    {
        const QString name = u"%1%2 at %3"_s.arg(page, options.isEmpty() ? QString() : u"."_s + options.first().toString()).arg(width);
        if (m_asked++ % parts != part)
            return;
        ++pages;
        app.window->resize(width, height);
        // The desktop gives a window its new size a moment later. A page opened before that is laid out for the old size,
        // maybe with a scroll bar it will not keep, and its first frame would show a jump that no person sees.
        const auto sized = [&] { return app.window->contentItem()->width() == width && app.window->contentItem()->height() == height; };
        if (!QTest::qWaitFor(sized, 5000))
            return fail(name, u"the window did not get its size"_s);
        const QPointer<QQuickItem> previous = app.page();
        app.open(page, options);
        // The first frame a person sees: a page comes into view once there is something to show.
        (void)QTest::qWaitFor([&] { return app.page() != nullptr && app.page()->opacity() > 0; }, 15'000);
        (void)app.window->grabWindow();
        // The same page at another size was not opened: it is laid out anew, which is not a jump.
        QList<Kept> first;
        if (app.page() != nullptr && (app.page() != previous || !options.isEmpty()))
            collect(app.page(), first);
        if (!wait(kSettleReadings) || app.page() == nullptr)
            return fail(name, u"no readings arrived"_s);
        // From the page as it is seen: until its first frame is drawn its parts have no places yet.
        (void)app.window->grabWindow();
        QList<Kept> before;
        collect(app.page(), before);
        items += int(before.size());
        for (const Kept &kept : std::as_const(first)) {
            if (!kept.part || kept.item == nullptr || !kept.item->isVisible())
                continue;
            const QRectF now = kept.item->mapRectToScene(kept.item->boundingRect());
            if (qAbs(now.x() - kept.place.x()) > 1 || qAbs(now.y() - kept.place.y()) > 1 || qAbs(now.height() - kept.place.height()) > 1)
                fail(name, u"jumped after opening, from %1,%2 height %3 to %4,%5 height %6: %7"_s.arg(kept.place.x()).arg(kept.place.y())
                               .arg(kept.place.height()).arg(now.x()).arg(now.y()).arg(now.height()).arg(kept.what));
        }
        QList<QQuickItem *> tables;
        lists(app.page(), tables);
        QList<QPair<QQuickItem *, QList<QPointer<QQuickItem>>>> rows;
        for (QQuickItem *const table : std::as_const(tables)) {
            const QList<QQuickItem *> children = table->property("contentItem").value<QQuickItem *>()->childItems();
            rows.append({table, QList<QPointer<QQuickItem>>(children.begin(), children.end())});
        }
        if (!wait(kReadings))
            return fail(name, u"the readings stopped"_s);

        QSet<QQuickItem *> known;
        for (const Kept &kept : std::as_const(before)) {
            if (kept.item == nullptr) {
                fail(name, u"was made anew: "_s + kept.what);
                continue;
            }
            known.insert(kept.item);
            const QRectF now = kept.item->mapRectToScene(kept.item->boundingRect());
            if (kept.part && kept.item->isVisible() && (qAbs(now.x() - kept.place.x()) > 1 || qAbs(now.y() - kept.place.y()) > 1))
                fail(name, u"moved from %1,%2 to %3,%4: %5"_s.arg(kept.place.x()).arg(kept.place.y()).arg(now.x()).arg(now.y()).arg(kept.what));
        }
        // A list whose rows were all replaced at once started over, which is what one sees as a flash.
        for (const auto &[table, old] : std::as_const(rows))
            if (old.size() > 2 && std::ranges::all_of(old, [](const QPointer<QQuickItem> &row) { return row == nullptr; }))
                fail(name, u"every row of a list was made anew"_s);
        // Measured as it is drawn: between a new text and the next frame its label still has the old width.
        (void)app.window->grabWindow();
        QStringList wrong;
        amounts(app.page(), wrong);
        for (const QString &text : std::as_const(wrong))
            fail(name, u"wrapped or cut: "_s + text);
    }

private:
    bool wait(int readings)
    {
        const qsizetype until = m_readings + readings;
        return QTest::qWaitFor([&] { return m_readings >= until; }, 15'000);
    }
    void fail(const QString &page, const QString &what)
    {
        ++failures;
        if (failures <= 60)
            qWarning("%ls: %ls", qUtf16Printable(page), qUtf16Printable(what));
        if (page != m_pictured && app.window != nullptr)
            app.window->grabWindow().save(m_folder.filePath(u"steady-%1.png"_s.arg(QString(page).replace(u' ', u'-'))));
        m_pictured = page;
    }
    QDir m_folder;
    QString m_pictured;
    int m_asked = 0;
    qsizetype m_readings = 0;  // how often the service sent new values
};

}  // namespace

int main(int argc, char **argv)
{
    const QApplication application(argc, argv);
    test::prepareApp();
    const QStringList arguments = QApplication::arguments();
    Steady steady(arguments.value(1, u"."_s));
    steady.parts = std::max(1, arguments.value(3, u"1"_s).toInt());
    steady.part = arguments.value(2, u"0"_s).toInt();
    if (steady.app.window == nullptr || !QTest::qWaitForWindowExposed(steady.app.window))
        return EXIT_FAILURE;
    steady.app.session.settings()->setIntervalMs(500);

    const auto *const hardware = steady.app.engine.singletonInstance<QObject *>("io.github.jithendiran.Argussweep", "Hardware");
    const QVariantMap pages = hardware == nullptr ? QVariantMap() : hardware->property("pages").value<QJSValue>().toVariant().toMap();
    if (pages.isEmpty())
        return EXIT_FAILURE;
    for (const int width : {420, 760, 1250, 1900})
        steady.look(u"overview"_s, {}, width, 900);
    for (const QString &page : {u"processes"_s, u"services"_s, u"connected"_s})
        steady.look(page, {}, 1250, 900);
    // Which parts this computer has is known a moment after the start.
    if (!QTest::qWaitFor([&] { return !steady.app.session.kinds().isEmpty(); }, 15'000))
        return EXIT_FAILURE;
    const QStringList kinds = steady.app.session.kinds();
    for (auto page = pages.cbegin(); page != pages.cend(); ++page) {
        const QVariantMap info = page->toMap();
        const QStringList needs = info.value(u"kinds"_s).toStringList();
        if (!info.value(u"always"_s).toBool() && !std::ranges::any_of(needs, [&](const QString &kind) { return kinds.contains(kind); }))
            continue;  // this computer has no such part
        const qsizetype tabs = info.value(u"tabs"_s).toList().size();
        for (int tab = 0; tab < std::max<qsizetype>(tabs, 1); ++tab)
            steady.look(page.key(), tabs == 0 ? QVariantMap() : QVariantMap{{u"tab"_s, tab}}, 1250, 2400);  // high: to see all of it
    }
    qInfo("%d pages with %d items looked at, %d failures, %d problems", steady.pages, steady.items, steady.failures, test::problems);
    return steady.pages > 0 && steady.items > 100 * steady.pages && steady.failures == 0 && test::problems == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
