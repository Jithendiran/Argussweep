#include "cli/rows.h"

#include <QHash>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace argussweep::cli {
namespace {

// Adds one process to the figures of a row.
void addTo(Row &row, const client::Process &process)
{
    const bool waiting = (process.flags & client::RatesWaiting) != 0;
    row.oneUser = row.members == 0 || (row.oneUser && row.user == process.user);
    row.user = process.user;
    ++row.members;
    row.waiting += waiting ? 1 : 0;
    row.driveLocked += (process.flags & client::IoDenied) != 0 ? 1 : 0;
    row.networkLocked += (process.flags & client::DevicesDenied) != 0 ? 1 : 0;
    row.stopped = row.stopped || process.state == u"T";
    row.usesGpu = row.usesGpu || (process.flags & client::UsesGpu) != 0;
    row.memory += process.memory;
    row.swap += process.swap;
    row.readTotal += process.readTotal;
    row.writeTotal += process.writeTotal;
    row.gpuMemory += process.gpuMemory;
    row.gpuReserved += process.gpuReserved;
    row.gpuShared += process.gpuShared;
    row.gpuSplit = row.gpuSplit || process.gpuSplit;
    row.connections += process.connections;
    row.openFiles += process.openFiles;
    row.threads += process.threads;
    row.readsKnown += (process.flags & client::MemoryReads) != 0 ? 1 : 0;
    row.readsLocked += (process.flags & client::MemoryReadsDenied) != 0 ? 1 : 0;
    row.keys.append(process.key);
    if (!waiting) {
        row.cpu += process.cpu;
        row.gpu = std::min(100.0, row.gpu + process.gpu);
        row.read += process.read;
        row.write += process.write;
        row.receive += process.receive;
        row.send += process.send;
        row.memoryRead += process.memoryRead;
        row.drive += process.read + process.write;
        row.network += process.receive + process.send;
    }
}

// The number a row is sorted by, where the largest comes first; 0 for the columns that are sorted from A or from the smallest.
double figure(const Row &row, Sort sort)
{
    switch (sort) {
    case Sort::Cpu: return row.cpu;
    case Sort::Memory: return double(row.memory);
    case Sort::Gpu: return row.gpu;
    case Sort::Drive: return row.drive;
    case Sort::Network: return row.network;
    case Sort::Read: return row.read;
    case Sort::Write: return row.write;
    case Sort::Download: return row.receive;
    case Sort::Upload: return row.send;
    case Sort::MemoryRead: return row.memoryRead;
    case Sort::Swap: return double(row.swap);
    case Sort::ReadTotal: return double(row.readTotal);
    case Sort::WriteTotal: return double(row.writeTotal);
    case Sort::GpuMemory: return double(row.gpuMemory);
    case Sort::GpuReserved: return double(row.gpuReserved);
    case Sort::GpuShared: return double(row.gpuShared);
    case Sort::Connections: return double(row.connections);
    case Sort::OpenFiles: return double(row.openFiles);
    case Sort::Threads: return double(row.threads);
    case Sort::User:
    case Sort::Priority:  // a small number is a high priority
    case Sort::State:
    case Sort::Pid:
    case Sort::Name: break;
    }
    return 0;
}

// Whether `a` stands above `b`. Equal rows go by name and number, so that they keep their places.
bool above(const Row &a, const Row &b, Sort sort)
{
    if (const double first = figure(a, sort), second = figure(b, sort); first != second)
        return first > second;
    if (sort == Sort::User)
        if (const int order = client::userName(a.user).compare(client::userName(b.user), Qt::CaseInsensitive); order != 0)
            return order < 0;
    if (sort == Sort::Priority && a.nice != b.nice)
        return a.nice < b.nice;
    if (sort == Sort::State && a.state != b.state)
        return a.state < b.state;
    if (sort == Sort::Pid && pidOf(a) != pidOf(b))
        return pidOf(a) < pidOf(b);
    if (const int order = a.name.compare(b.name, Qt::CaseInsensitive); order != 0)
        return order < 0;
    return a.key.pid != b.key.pid ? a.key.pid < b.key.pid : a.app < b.app;
}

}  // namespace

quint32 pidOf(const Row &row) { return row.members == 1 ? row.keys.value(0).pid : 0; }

const QList<ColumnDef> &columnDefs()
{
    static const QList<ColumnDef> columns{
        {Sort::Cpu, u"cpu"_s, u"CPU"_s, {}, u"Processor"_s, 7},
        {Sort::Memory, u"memory"_s, u"MEMORY"_s, {}, u"Memory"_s, 11},
        {Sort::Gpu, u"gpu"_s, u"GPU"_s, {}, u"Graphics"_s, 6},
        {Sort::Drive, u"drive"_s, u"DRIVE"_s, u"/s"_s, u"Drive"_s, 8},
        {Sort::Network, u"network"_s, u"NET"_s, u" b/s"_s, u"Network"_s, 9},
        {Sort::Read, u"readRate"_s, u"READ"_s, u"/s"_s, u"Read"_s, 8},
        {Sort::Write, u"writeRate"_s, u"WRITE"_s, u"/s"_s, u"Write"_s, 8},
        {Sort::Download, u"receive"_s, u"DOWN"_s, u" b/s"_s, u"Download"_s, 10},
        {Sort::Upload, u"send"_s, u"UP"_s, u" b/s"_s, u"Upload"_s, 9},
        {Sort::MemoryRead, u"memoryRead"_s, u"RAM"_s, u"/s"_s, u"Read from RAM"_s, 8},
        {Sort::Swap, u"swap"_s, u"SWAP"_s, {}, u"In swap"_s, 11},
        {Sort::ReadTotal, u"readTotal"_s, u"READ ALL"_s, {}, u"Read in all"_s, 11},
        {Sort::WriteTotal, u"writeTotal"_s, u"WRITTEN"_s, {}, u"Written in all"_s, 11},
        {Sort::GpuReserved, u"gpuReserved"_s, u"GPU RESERVED"_s, {}, u"Graphics reserved"_s, 13},
        {Sort::GpuShared, u"gpuShared"_s, u"GPU SHARED"_s, {}, u"Graphics shared"_s, 12},
        {Sort::GpuMemory, u"gpuMemory"_s, u"GPU MEM"_s, {}, u"Graphics memory"_s, 11},
        {Sort::Connections, u"connections"_s, u"CONNS"_s, {}, u"Connections"_s, 8},
        {Sort::OpenFiles, u"openFiles"_s, u"ON DRIVES"_s, {}, u"Files on drives"_s, 11},
        {Sort::Threads, u"threads"_s, u"THREADS"_s, {}, u"Threads"_s, 10},
        {Sort::User, u"user"_s, u"USER"_s, {}, u"User"_s, 12},
        {Sort::Priority, u"priority"_s, u"PRIO"_s, {}, u"Priority"_s, 7},
        {Sort::State, u"state"_s, u"STATE"_s, {}, u"State"_s, 10},
        {Sort::Pid, u"pid"_s, u"PID"_s, {}, u"ID"_s, 9},
    };
    return columns;
}

const ColumnDef &columnDef(Sort id) { return *std::ranges::find(columnDefs(), id, &ColumnDef::id); }

std::pair<int, int> widthLimits(const QString &key) { return key == u"name" ? std::pair{8, 120} : std::pair{4, 40}; }

TableLayout sensible(const TableLayout &layout)
{
    TableLayout out;
    if (!layout.columns.isEmpty()) {
        out.columns.append(u"name"_s);  // also says that the person chose, when nothing else is left
        for (const ColumnDef &column : columnDefs())
            if (layout.columns.contains(column.key))
                out.columns.append(column.key);
    }
    const auto take = [&](const QString &key) {
        if (const int width = layout.widths.value(key, 0); width > 0)
            out.widths.insert(key, std::clamp(width, widthLimits(key).first, widthLimits(key).second));
    };
    take(u"name"_s);
    for (const ColumnDef &column : columnDefs())
        take(column.key);
    return out;
}

QList<Row> buildRows(const QList<client::Process> &processes, client::AppGroups &groups, const RowChoice &choice, quint64 kernelMemory)
{
    struct Group {
        Row total;
        QList<Row> members;
        QSet<quint32> numbers;
        QList<std::pair<quint32, client::ProcessKey>> parents;
    };
    QHash<QString, Group> found;
    for (const client::Process &process : processes) {
        const client::AppGroup &app = groups.find(process.app, (process.flags & client::KernelThread) != 0);
        if (!choice.filter.isEmpty() && !process.name.contains(choice.filter, Qt::CaseInsensitive) && !app.name.contains(choice.filter, Qt::CaseInsensitive)
            && QString::number(process.key.pid) != choice.filter && client::userName(process.user).compare(choice.filter, Qt::CaseInsensitive) != 0)
            continue;
        Group &group = found[app.key];
        group.total.group = true;
        group.total.app = app.key;
        group.total.name = app.name;
        group.total.collection = app.collection;
        addTo(group.total, process);
        Row row{.app = app.key, .name = process.name, .key = process.key};
        addTo(row, process);
        row.nice = process.nice;
        row.state = process.state;
        row.roots = row.keys;
        group.members.append(row);
        group.numbers.insert(process.key.pid);
        group.parents.append({process.parent, process.key});
    }
    QList<Row> top;
    for (Group &group : found) {
        if (group.members.size() == 1) {  // what only one process has is also its app's
            group.total.nice = group.members.first().nice;
            group.total.state = group.members.first().state;
        }
        for (const auto &[parent, key] : std::as_const(group.parents))
            if (!group.numbers.contains(parent))
                group.total.roots.append(key);
        if (group.total.app == client::kKernelApp && kernelMemory > 0)
            group.total.memory = kernelMemory;
        group.total.open = !choice.filter.isEmpty() || choice.open.contains(group.total.app);
        if (choice.grouped)
            top.append(group.total);
        else
            top.append(group.members);
    }
    const auto order = [&](const Row &a, const Row &b) { return above(a, b, choice.sort); };
    std::ranges::sort(top, order);
    if (!choice.grouped)
        return top;
    QList<Row> rows;
    for (const Row &row : std::as_const(top)) {
        rows.append(row);
        if (row.open) {
            QList<Row> members = found.value(row.app).members;
            std::ranges::sort(members, order);
            rows.append(members);
        }
    }
    return rows;
}

}  // namespace argussweep::cli
