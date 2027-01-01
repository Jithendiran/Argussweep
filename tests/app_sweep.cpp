// app_sweep FOLDER units|layout: opens every page, tab, panel and popup of the real app and reads every text on it.
//   units    at 1250x800, in several sets of units, changed while the view is open
//   layout   at the smallest size the window allows, and at three larger ones, with a picture of each
// Fails on a broken text ("nan", "%1", "undefined"), a QML warning, or a temperature or clock that ignores its setting.
// Texts that are cut, and amounts in another unit than chosen, are listed: a person looks at them. Too slow for every
// change, so it is started by hand: run-app-tour.sh BUILD PICTURES sweep units|layout.
// SWEEP_ONLY=about,services opens only the views whose names start like that: to try a fix without the whole round.
#include "app_window.h"

#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cstdio>
#include <functional>

using namespace argussweep;
using namespace Qt::StringLiterals;

namespace {

constexpr int kShown = 900, kAfterChange = 1300;  // for a view to stand, and for new units to arrive

struct Text {
    QString text;
    bool truncated = false, clipped = false;
};

// True for a label, a field or a text that can be selected.
bool isText(const QQuickItem *item)
{
    return item->inherits("QQuickText") || item->inherits("QQuickTextInput") || item->inherits("QQuickTextEdit");
}

// Every text in sight. `clipped`: its letters run past an edge that nothing scrolls sideways to.
void collect(QQuickItem *item, const QRectF &clip, bool sideScroll, QList<Text> &found)
{
    if (!item->isVisible() || item->opacity() < 0.05)
        return;
    const QRectF bounds = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    if (isText(item) && !item->property("text").toString().isEmpty()) {
        const qreal wide = item->property("contentWidth").toReal();
        const QVariant effective = item->property("effectiveHorizontalAlignment");
        const int across = (effective.isValid() ? effective : item->property("horizontalAlignment")).toInt();
        const qreal x = across == Qt::AlignRight ? item->width() - wide : across == Qt::AlignHCenter ? (item->width() - wide) / 2 : 0;
        const QRectF painted = item->mapRectToScene(QRectF(x, 0, wide, item->height()));
        if (painted.intersects(clip))
            found.append({item->property("text").toString(), item->property("truncated").toBool(),
                          !sideScroll && (painted.left() < clip.left() - 2 || painted.right() > clip.right() + 2)});
    }
    const QRectF inner = item->clip() ? clip.intersected(bounds) : clip;
    sideScroll = sideScroll || (item->inherits("QQuickFlickable") && item->property("contentWidth").toReal() > item->width() + 1);
    for (QQuickItem *child : item->childItems())
        collect(child, inner, sideScroll, found);
}

// Every item in sight with this object name.
void named(QQuickItem *from, const QString &name, QList<QQuickItem *> &found)
{
    if (!from->isVisible())
        return;
    if (from->objectName() == name)
        found.append(from);
    for (QQuickItem *child : from->childItems())
        named(child, name, found);
}

// Opens everything folded away, also what only appears after another part was opened.
void unfold(QQuickWindow *window)
{
    for (int pass = 0; pass < 3; ++pass) {
        QList<QQuickItem *> folds, groups;
        named(window->contentItem(), u"fold"_s, folds);
        bool any = false;
        for (QQuickItem *fold : std::as_const(folds)) {
            const QQuickItem *const owner = fold->parentItem();
            if (owner != nullptr && owner->property("open").isValid() && !owner->property("open").toBool()) {
                QMetaObject::invokeMethod(fold, "clicked");
                any = true;
            }
        }
        named(window->contentItem(), u"groupHeading"_s, groups);
        for (QQuickItem *group : std::as_const(groups))
            if (group->property("closed").toBool()) {
                QMetaObject::invokeMethod(group, "clicked");
                any = true;
                break;  // the list makes its headings anew
            }
        if (!any)
            return;
        QTest::qWait(200);
    }
}

struct View {
    QString name;
    std::function<void()> open;
};

// Every view of the app on this computer.
QList<View> allViews(test::AppWindow &app)
{
    QQuickWindow *const window = app.window;
    QList<View> views;
    const auto page = [&](const QString &label, const QString &name, const QVariantMap &options = {}) {
        views.append({label, [&app, name, options] {
                          QMetaObject::invokeMethod(app.window, "closeInspector");
                          app.open(name, options);
                          QTest::qWait(kShown);
                          unfold(app.window);
                      }});
    };
    page(u"overview"_s, u"overview"_s);
    page(u"processes"_s, u"processes"_s);
    views.append({u"processes-all-columns"_s, [&app] {
                      app.open(u"processes"_s);
                      app.session.settings()->setColumns(u"processes"_s, {u"name"_s, u"cpu"_s, u"memory"_s, u"memoryRead"_s, u"swap"_s, u"readRate"_s,
                          u"writeRate"_s, u"readTotal"_s, u"writeTotal"_s, u"gpu"_s, u"gpuReserved"_s, u"gpuShared"_s, u"gpuMemory"_s, u"receive"_s, u"send"_s, u"connections"_s,
                          u"openFiles"_s, u"threads"_s, u"user"_s, u"priority"_s, u"state"_s, u"pid"_s});
                      QTest::qWait(kShown);
                  }});
    views.append({u"processes-all-columns-scrolled"_s, [window] {
                      QQuickItem *const list = test::find(window->contentItem(), "objectName", u"processList"_s);
                      if (list != nullptr)
                          list->setProperty("contentX", std::max(0.0, list->property("contentWidth").toReal() - list->width()));
                      QTest::qWait(kShown);
                  }});
    views.append({u"services"_s, [&app] {
                      app.session.settings()->resetColumns(u"processes"_s);
                      app.open(u"services"_s);
                      QTest::qWait(3000);  // systemd answers after a while
                  }});
    const auto *const hardware = app.engine.singletonInstance<QObject *>("io.github.jithendiran.Argussweep", "Hardware");
    const QVariantMap pages = hardware == nullptr ? QVariantMap() : hardware->property("pages").value<QJSValue>().toVariant().toMap();
    for (auto info = pages.cbegin(); info != pages.cend(); ++info) {
        const qsizetype tabs = info->toMap().value(u"tabs"_s).toList().size();
        if (tabs == 0)
            page(info.key(), info.key());
        for (int tab = 0; tab < tabs; ++tab)
            page(u"%1-%2"_s.arg(info.key()).arg(tab), info.key(), {{u"tab"_s, tab}});
    }
    page(u"connected"_s, u"connected"_s);
    page(u"settings"_s, u"settings"_s);
    const QList<client::Device> devices = app.session.devices();
    for (const client::Device &device : devices) {
        const QString pageName = device.kind == u"disk" ? u"storage"_s : device.kind == u"net" ? u"network"_s : QString();
        if (!pageName.isEmpty())
            page(pageName + u'-' + device.id.section(u':', 1), pageName, {{u"device"_s, device.id}});
    }
    for (const QString &list : {QString(), u"files"_s, u"connections"_s, u"threads"_s, u"limits"_s, u"environment"_s})
        views.append({list.isEmpty() ? u"panel-process"_s : u"panel-process-"_s + list, [&app, window, list] {
                          if (list.isEmpty()) {
                              app.open(u"processes"_s);
                              QTest::qWait(kShown);
                              app.inspect(quint32(QCoreApplication::applicationPid()));
                              QTest::qWait(kShown);
                          }
                          QList<QQuickItem *> tabs;
                          named(window->contentItem(), u"panelTab"_s, tabs);
                          for (QQuickItem *tab : std::as_const(tabs))
                              if (tab->property("name").toString() == list)
                                  QMetaObject::invokeMethod(tab, "clicked");
                          QTest::qWait(kShown);
                          unfold(window);
                      }});
    bool device = false;
    for (const client::Device &each : devices) {
        if (each.kind == u"usb" && !device) {
            device = true;
            views.append({u"panel-device"_s, [&app, window, each] {
                              app.open(u"connected"_s);
                              QTest::qWait(kShown);
                              QMetaObject::invokeMethod(app.window, "inspectDevice", each.id);
                              QTest::qWait(kShown);
                              unfold(window);
                          }});
        }
        if (each.kind == u"drive-health")
            views.append({u"panel-drive-"_s + each.id.section(u':', 1), [&app, window, each] {
                              app.open(u"storage"_s);
                              QTest::qWait(kShown);
                              QMetaObject::invokeMethod(app.window, "inspectDrive", each.id.section(u':', 1), each.name);
                              QTest::qWait(kShown);
                              unfold(window);
                          }});
    }
    views.append({u"about"_s, [&app] {
                      QMetaObject::invokeMethod(app.window, "closeInspector");
                      app.open(u"overview"_s);
                      QTest::qWait(kShown);
                      app.open(u"about"_s);
                      QTest::qWait(kShown);
                  }});
    return views;
}

// What the log says at the end: each finding once, with the views it was seen in.
using Findings = QMap<QString, QSet<QString>>;

// One list of the log: its title, how many, and each finding.
void report(const char *title, const Findings &findings)
{
    std::printf("=== %s: %lld\n", title, qlonglong(findings.size()));
    for (auto finding = findings.cbegin(); finding != findings.cend(); ++finding) {
        QStringList views(finding->cbegin(), finding->cend());
        views.sort();
        std::printf("  %s  [%s%s]\n", qPrintable(finding.key().simplified().left(110)), qPrintable(views.mid(0, 4).join(u", "_s)),
                    views.size() > 4 ? ", ..." : "");
    }
}

// What a text looks like when a value did not make it into its sentence.
const QRegularExpression kBroken(
    uR"(\bnan\b|\bundefined\b|\bnull\b|\[object|(?<![A-Za-z])inf(?![A-Za-z])|%[0-9n]\b|(?<![\w.])-\d+(\.\d+)? ?(%|[KMGT]i?B|°|W\b))"_s,
    QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);

// The units a set does not allow in a text; `pattern` captures the unit.
void foreign(const QString &text, const QRegularExpression &pattern, const QStringList &allowed, const QString &view, Findings &found)
{
    if (allowed.isEmpty())
        return;
    for (auto match = pattern.globalMatch(text); match.hasNext();)
        if (!allowed.contains(match.next().captured(1)))
            found[text].insert(view);
}

}  // namespace

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    test::prepareApp();
    const QString folder = application.arguments().value(1), mode = application.arguments().value(2);
    if (mode != u"units" && mode != u"layout") {
        std::printf("app_sweep FOLDER units|layout\n");
        return EXIT_FAILURE;
    }
    test::AppWindow app;
    if (app.window == nullptr)
        return EXIT_FAILURE;
    QQuickWindow *const window = app.window;
    app.session.settings()->setColumnTotals(true);
    // Which parts this computer has, and the second reading that speeds need.
    if (!QTest::qWaitFor([&] { return !app.session.kinds().isEmpty(); }, 15'000))
        return EXIT_FAILURE;
    QTest::qWait(5000);

    QList<View> views = allViews(app);
    const QStringList only = qEnvironmentVariable("SWEEP_ONLY").split(u',', Qt::SkipEmptyParts);
    if (!only.isEmpty())
        views.removeIf([&only](const View &view) {
            return std::none_of(only.begin(), only.end(), [&view](const QString &start) { return view.name.startsWith(start); });
        });
    Findings broken, cut, clipped, fixed, amounts;
    const auto read = [&](const QString &view) {
        QList<Text> found;
        collect(window->contentItem(), QRectF(0, 0, window->width(), window->height()), false, found);
        for (const Text &text : std::as_const(found))
            if (kBroken.match(text.text).hasMatch())
                broken[text.text].insert(view);
        return found;
    };

    if (mode == u"units") {
        window->resize(1250, 800);
        using S = app::Settings;
        struct Set {
            QString name;
            QList<int> choices;                          // in the order of Settings::Choice
            QStringList temperatures, clocks, amounts;   // the units it allows; empty: any
        };
        const QList<Set> sets{
            {u"default"_s, {0, 0, 0, 0, 0, 0, 2, 0, 0, 0}, {u"°C"_s}, {}, {}},
            {u"mixed"_s, {1, 0, 0, 0, 2, 0, 1, 0, 1, 1}, {u"°F"_s}, {u"MHz"_s}, {}},
            {u"mega"_s, {0, 2, 1, 2, 0, 2, 2, 2, 2, 2}, {u"K"_s}, {u"GHz"_s}, {u"MiB"_s, u"MB"_s, u"Mbit"_s}},
            {u"tera"_s, {0, 4, 0, 4, 0, 4, 0, 4, 0, 0}, {u"°C"_s}, {}, {u"TiB"_s}},
            {u"back"_s, {0, 0, 0, 0, 0, 0, 2, 0, 0, 0}, {u"°C"_s}, {}, {}}};
        const QRegularExpression temperature(u"-?\\d+\\s?(°C|°F|K)(?!\\w)"_s), clock(u"\\d\\s?(MHz|GHz)\\b"_s),
            amount(u"(?<![\\w.])\\d[\\d,.]*\\s?([KMGT]iB|[kMGT]B|[kMGT]bit|bit|B)(?:/s)?(?![\\w/])"_s);
        for (const View &view : views) {
            view.open();
            for (const Set &set : sets) {
                for (int choice = 0; choice < S::ChoiceCount; ++choice)
                    app.session.settings()->setChoice(choice, set.choices[choice]);
                QTest::qWait(kAfterChange);
                for (const Text &text : read(view.name)) {
                    const QString where = view.name + u" ("_s + set.name + u')';
                    foreign(text.text, temperature, set.temperatures, where, fixed);
                    foreign(text.text, clock, set.clocks, where, fixed);
                    foreign(text.text, amount, set.amounts, where, amounts);
                }
            }
            std::printf("done %s\n", qPrintable(view.name));
            std::fflush(stdout);
        }
    } else {
        // Never below the window's own smallest size: nobody can make it smaller, and what breaks there is no fault.
        const QList<QSize> sizes{window->minimumSize(), {640, 700}, {1250, 800}, {1920, 1010}};
        for (const QSize &size : sizes) {
            const QString label = u"%1x%2"_s.arg(size.width()).arg(size.height());
            for (const View &view : views) {
                window->resize(size);
                view.open();
                for (const Text &text : read(view.name)) {
                    if (text.truncated)
                        cut[label + u"  "_s + text.text].insert(view.name);
                    if (text.clipped)
                        clipped[label + u"  "_s + text.text].insert(view.name);
                }
                window->grabWindow().save(u"%1/%2-%3.png"_s.arg(folder, view.name, label));
            }
            std::printf("done size %s\n", qPrintable(label));
            std::fflush(stdout);
        }
    }
    report("broken texts", broken);
    report("temperatures and clocks that ignore the setting", fixed);
    report("amounts in another unit than chosen (look: some are names, such as a USB speed)", amounts);
    report("cut short with …", cut);
    report("run past an edge", clipped);
    std::printf("SWEEP %lld views, %d QML warnings\n", qlonglong(views.size()), test::problems);
    return broken.isEmpty() && fixed.isEmpty() && test::problems == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
