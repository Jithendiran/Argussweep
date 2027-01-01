// The rows of the "Apps" page: processes filtered, grouped into apps, added up and sorted.
#pragma once
#include "client/app_group.h"
#include "client/types.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <utility>

namespace argussweep::cli {

// The columns of the table, which are also what it can be sorted by; in the order they are offered and shown in.
enum class Sort {
    Cpu, Memory, Gpu, Drive, Network, Read, Write, Download, Upload, MemoryRead, Swap, ReadTotal, WriteTotal, GpuReserved, GpuShared, GpuMemory,
    Connections, OpenFiles, Threads, User, Priority, State, Pid, Name
};

struct ColumnDef {
    Sort id;
    QString key;      // what it is saved as: the window's name of the column, where the window has it
    QString title;    // of the heading
    QString unit;     // behind the title, where there is room
    QString label;    // in the list of columns
    int width;        // as it starts
};

// Every column but the name.
[[nodiscard]] const QList<ColumnDef> &columnDefs();
// The column of one id; `id` is not Sort::Name.
[[nodiscard]] const ColumnDef &columnDef(Sort id);

// The columns the person chose and the widths they gave, by the keys of columnDefs() and "name".
struct TableLayout {
    QStringList columns = {};          // empty: as many of the usual ones as fit; else "name" and the chosen ones
    QHash<QString, int> widths = {};   // of those that are not as they start
};
// A layout with only known columns and widths that can be drawn: a settings file is not trusted to be sensible.
[[nodiscard]] TableLayout sensible(const TableLayout &layout);
// The narrowest and widest a column, or the name, can be made.
[[nodiscard]] std::pair<int, int> widthLimits(const QString &key);

struct Row {
    bool group = false;
    bool open = false;        // a group whose processes are shown
    bool collection = false;  // no actions on all of it at once
    QString app = {};              // key of the app
    QString name = {};
    client::ProcessKey key = {};  // of one process; empty for a group
    QList<client::ProcessKey> keys = {};  // the processes behind the row
    QList<client::ProcessKey> roots = {};  // those of them whose parent is not among them: asked to quit, they end the rest
    int members = 0;
    int waiting = 0;  // those of them with no shares and speeds yet
    int driveLocked = 0, networkLocked = 0;  // those whose use Linux does not show
    double cpu = 0, gpu = 0, drive = 0, network = 0;
    quint64 memory = 0;
    double read = 0, write = 0, receive = 0, send = 0, memoryRead = 0;
    quint64 swap = 0, readTotal = 0, writeTotal = 0, gpuMemory = 0, connections = 0, openFiles = 0, threads = 0;
    int readsKnown = 0, readsLocked = 0;  // those whose reads from RAM are measured, or hidden by Linux
    quint32 user = 0;
    bool oneUser = true;   // all of them are of that user
    int nice = 0;          // of one process, and of an app that has only one
    QString state = {};    // Linux's letter, likewise
    bool usesGpu = false;  // one of them has the graphics processor open
    quint64 gpuReserved = 0, gpuShared = 0;  // the two parts of gpuMemory
    bool gpuSplit = false;  // the parts are known
    bool stopped = false;  // one of them is paused
};

struct RowChoice {
    Sort sort = Sort::Cpu;
    bool grouped = true;
    QString filter = {};  // part of a name, an app or a user, or a process number
    QSet<QString> open = {};  // keys of the groups shown with their processes
};

// The process number of a row of one process, or of an app that has only one; 0 for an app of several.
[[nodiscard]] quint32 pidOf(const Row &row);

// The rows to show. `kernelMemory`: what Linux uses for itself, which its threads do not have as their own; 0: not known.
[[nodiscard]] QList<Row> buildRows(const QList<client::Process> &processes, client::AppGroups &groups, const RowChoice &choice, quint64 kernelMemory);

}  // namespace argussweep::cli
