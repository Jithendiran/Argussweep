// The live view of argussweepctl: the pages of the window, drawn in a terminal. It knows nothing of the terminal
// itself: it is given keys and a size, and gives back lines, so that tests can read what it shows.
#pragma once
#include "cli/canvas.h"
#include "cli/pages.h"
#include "cli/rows.h"
#include "client/admin_access.h"
#include "client/format.h"
#include "client/monitor_source.h"

#include <QHash>
#include <QSet>
#include <deque>
#include <functional>
#include <optional>

namespace argussweep::cli {

enum class Key { Text, Up, Down, Left, Right, PageUp, PageDown, Home, End, Enter, Escape, Tab, BackTab, Backspace };
struct KeyPress {
    Key key = Key::Text;
    QChar text{};  // of Key::Text
};

// The keys that open the pages, in the order of the sidebar; none of them does anything else.
inline constexpr QStringView kPageKeys = u"1234567890bdehi";

// The name under which the history of a row is kept.
[[nodiscard]] QString rowId(const Row &row);

class LiveView : public QObject {
    Q_OBJECT
public:
    // `admin`: what "Unlock" and the processor's power come from; without it both are left out.
    LiveView(client::MonitorSource &source, client::AdminAccess *admin, QObject *parent = nullptr);

    // The units the person chose in the settings; without this call, those of a new computer in metric units.
    void setUnits(const client::UnitChoices &units) { m_units = units; }
    // Starts reading.
    void start();
    // Does what a key asks for.
    void press(const KeyPress &press);
    // The whole screen: `height` lines of `width` columns each.
    [[nodiscard]] Lines frame(int width, int height);
    // The columns of the table of apps and their widths, as the person left them.
    void setTableLayout(const TableLayout &layout);
    [[nodiscard]] const TableLayout &tableLayout() const { return m_layout; }

Q_SIGNALS:
    void changed();  // another frame() would be different
    void layoutChanged();  // the person changed the columns or a width: to be kept
    void quit();  // the person is done

private:
    using History = std::deque<double>;
    // What the keys go to.
    enum class Mode { Browse, Filter, Confirm, Priority, List, Help, Columns };
    // One long list of a process, shown over the page.
    struct Listing {
        client::ProcessKey process;
        QString name, list;
        client::TextTable table;
        bool read = false;
        int scroll = 0;
    };
    // One change to some processes, done one after the other.
    struct Job {
        QString name, action, argument;
        QList<client::ProcessKey> keys;
        int done = 0;
        std::optional<client::SourceError> worst;
    };

    // ---- readings (live.cpp)
    // Whether the reads from RAM are on screen.
    [[nodiscard]] bool wantsMemoryReads() const;
    // Says which topics are read now.
    void applyTopics();
    // Takes over new readings of devices, or of processes.
    void takeDevices();
    // Also where everything that happens once a reading is started.
    void takeProcesses();
    // Puts the helper's processor power in the place of "administrator only".
    void mergeDevices();
    // Asks for the details of the chosen process, and the list that is open.
    void askDetails();
    // Reads the open list again.
    void askList();
    // The processes on screen: the helper's while unlocked.
    [[nodiscard]] const QList<client::Process> &processes() const;
    // Devices of some kinds, in the order of the kinds.
    [[nodiscard]] QList<const client::Device *> devicesOf(const QStringList &kinds) const;
    // The first device of a kind; nullptr when there is none.
    [[nodiscard]] const client::Device *firstOf(const QString &kind) const;
    // A reading as a number; NaN when it has none. As text for people; empty when the device has no such reading.
    [[nodiscard]] static double number(const client::Device *device, QStringView metric);
    // A reading as people read it, with its unit, or why there is none.
    [[nodiscard]] QString text(const client::Device *device, const QString &metric) const;
    // What a reading is called.
    [[nodiscard]] QString label(const QString &metric) const;
    // The last minutes of a reading of a device.
    [[nodiscard]] const History &history(const client::Device *device, const QString &metric) const;
    // The rows of the apps page as they are now.
    [[nodiscard]] QList<Row> rows();

    // ---- keys (live.cpp)
    void browseKey(const KeyPress &press);
    // The keys that only the apps page has.
    void appsKey(const KeyPress &press);
    // The keys of the list of columns.
    void columnsKey(const KeyPress &press);
    // The columns the table has: the chosen ones, or the usual ones that fitted.
    [[nodiscard]] QStringList shownColumns() const;
    // Opens a page.
    void open(const QString &page);
    // The pages that have something to show.
    [[nodiscard]] QList<const PageDef *> shownPages() const;
    // The open page.
    [[nodiscard]] const PageDef &page() const;
    // Moves the choice of a list by `steps` rows.
    void move(int steps);
    // Remembers the row at `index` of the apps page as chosen.
    void choose(const QList<Row> &rows, int index);
    // Where the chosen row is now; -1 when there are no rows.
    [[nodiscard]] int chosenIndex(const QList<Row> &rows) const;
    // Actions on the chosen row; quitting is asked about first.
    void ask(const QString &action);
    // Starts a change to some processes.
    void act(const QString &name, const QList<client::ProcessKey> &keys, const QString &action, const QString &argument);
    // Changes the next process of a job, and says how it went after the last one.
    void step(Job job, bool asAdmin);
    // A message for the last line, until a few readings later.
    void say(const QString &message);

    // ---- drawing (draw.cpp)
    [[nodiscard]] Line header(int width) const;
    // The list of pages.
    [[nodiscard]] Lines sidebar(int height) const;
    // The last line: keys, a question or a message.
    [[nodiscard]] Line footer() const;
    // What is right of the sidebar.
    [[nodiscard]] Lines body(int width, int height);
    // The pages that are drawn in their own way.
    [[nodiscard]] Lines overview(int width) const;
    // The processor's page: activity, each thread, its facts.
    [[nodiscard]] Lines processor(int width) const;
    // Any other page, from its description in pages.cpp.
    [[nodiscard]] Lines hardware(const PageDef &page, int width) const;
    // One device in a box: its graphs, then its readings.
    [[nodiscard]] Lines deviceCard(const PageDef &page, const client::Device &device, int width) const;
    // Devices as rows.
    [[nodiscard]] Lines deviceTable(const TableDef &table, int width) const;
    // The apps that use the most of one thing.
    [[nodiscard]] Lines topApps(const QString &title, Sort sort, int width, int count) const;
    // The services of systemd.
    [[nodiscard]] Lines services(int width, int height);
    // The table of apps and processes.
    [[nodiscard]] Lines apps(int width, int height);
    // The list of columns, to show, hide and size them.
    [[nodiscard]] Lines columnList(int width, int height) const;
    // The details of the chosen row, at the side.
    [[nodiscard]] Lines panel(const Row &row, int width, int height) const;
    // One list of a process.
    [[nodiscard]] Lines listing(int width, int height);
    // Every key.
    [[nodiscard]] static Lines help();

    client::MonitorSource &m_source;
    client::UnitChoices m_units;
    client::AdminAccess *m_admin;
    QList<client::Device> m_devices;
    QList<client::Device> m_power;  // from the helper
    QList<client::Process> m_adminProcesses;
    QSet<QString> m_kinds;  // every kind of device seen
    QHash<QString, History> m_history;
    QHash<QString, History> m_rowHistory;  // of processes and apps, by rowId()
    mutable client::AppGroups m_groups;    // only remembers answers
    QList<client::Reading> m_details;      // of m_detailsOf
    client::ProcessKey m_detailsOf;
    Listing m_listing;
    Mode m_mode = Mode::Browse;
    QString m_page = QStringLiteral("overview");
    RowChoice m_choice;
    // The chosen row of the apps page, by what it is, so that sorting does not move the choice to something else.
    bool m_chosen = false;
    QString m_chosenApp;
    client::ProcessKey m_chosenKey;
    int m_chosenAt = 0;
    QString m_serviceFilter;
    int m_service = 0;
    int m_scroll = 0;     // of a page that is longer than the screen
    int m_listTop = 0;    // the first row shown of a list
    TableLayout m_layout;
    QStringList m_fitted{QStringLiteral("cpu"), QStringLiteral("memory"), QStringLiteral("gpu"), QStringLiteral("drive"),
                         QStringLiteral("network")};  // the usual columns, and then those of them that fitted
    int m_columnAt = 0;       // the first column shown of a table that is wider than the screen
    int m_nameWidth = 24;     // as last drawn
    QHash<QString, int> m_drawnWidths;  // of every other column, as last drawn
    bool m_scrolls = false;   // the table as last drawn was wider than the screen
    bool m_followSort = false;  // bring the column sorted by into view
    int m_pick = 0;           // in the list of columns: 0 is the name, then columnDefs()
    int m_height = 20;    // of the body, as last drawn: for Page Up and Page Down
    QString m_message;
    int m_messageAge = 0;
    QString m_question;
    std::function<void(const QString &)> m_yes;  // what is done once confirmed, or with the chosen priority
    int m_samples = 0;
    bool m_looked = false;  // every kind of hardware has been asked for once
    bool m_askingDetails = false, m_askingList = false, m_askingAdmin = false, m_askingPower = false;
};

}  // namespace argussweep::cli
