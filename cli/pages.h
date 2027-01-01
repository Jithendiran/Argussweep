// Which pages the live view has, and what is read and shown for each: the one place that names them.
#pragma once
#include "cli/canvas.h"
#include "cli/rows.h"

#include <QList>
#include <QStringList>
#include <optional>

namespace argussweep::cli {

// A table of devices below the cards of a page. No metrics: every reading of each device, in one line.
struct TableDef {
    QString title;
    QStringList kinds;
    QStringList metrics;
};

struct PageDef {
    QString id = {};
    QString title = {};  // in the sidebar, short
    QString subtitle = {};
    bool hardware = false;  // listed under "Hardware"
    bool always = true;     // false: listed only when one of `kinds` is there
    QStringList kinds = {};      // devices that make the page appear
    QStringList cards = {};      // kinds of devices shown each in a box of its own
    QStringList graphs = {};     // readings of those devices that are drawn over time
    QList<TableDef> tables = {};
    QStringList topics = {};  // read while the page is open
    std::optional<Sort> programs = {};  // the apps that use this most are listed at the end
    Style style = Style::Bold;
};

// Every page, in the order of the sidebar.
[[nodiscard]] const QList<PageDef> &pageDefs();

}  // namespace argussweep::cli
