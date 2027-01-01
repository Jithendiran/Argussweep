// The data that comes over D-Bus, as Qt types. Matches docs/API.md.
#pragma once
#include <QDBusArgument>
#include <QHash>
#include <QList>
#include <QString>
#include <QVariant>

namespace argussweep::client {

enum class ReadingStatus : uchar { Ok, Waiting, NeedsAdmin, Unsupported, Failed };

struct Reading {
    QString id;
    ReadingStatus status = ReadingStatus::Failed;
    QVariant value;  // double or QString
    bool operator==(const Reading &) const = default;
};

struct Device {
    QString id, kind, parent, name;
    QList<Reading> readings;
    // One reading of the device; nullptr when it does not have it.
    [[nodiscard]] const Reading *find(QStringView metric) const;
};

struct ProcessKey {
    quint32 pid = 0;
    quint64 start = 0;  // a number can be given to another process later; both together cannot
    bool operator==(const ProcessKey &) const = default;
};
// Lets a process key be used in QHash and QSet.
inline size_t qHash(const ProcessKey &key, size_t seed = 0) { return qHashMulti(seed, key.pid, key.start); }

// Same bits as ProcessFlag in core/process/table.h.
enum ProcessFlag : quint32 {
    KernelThread = 1U << 0, RatesWaiting = 1U << 1, IoDenied = 1U << 2, DevicesDenied = 1U << 3,
    UsesCamera = 1U << 4, UsesGpu = 1U << 5, UsesNpu = 1U << 6, UsesNetwork = 1U << 7,
    MemoryReads = 1U << 8, MemoryReadsDenied = 1U << 9,
};

// What a process does with one particular device; the meaning of the numbers is in core/process/table.h.
struct DeviceUse {
    QString device;
    double first = 0, second = 0;
    quint32 count = 0;
    bool operator==(const DeviceUse &) const = default;
};

struct Process {
    ProcessKey key;
    quint32 parent = 0, user = 0;
    QString name, app, state;
    quint32 threads = 0;
    int nice = 0;
    double cpu = 0;
    quint64 memory = 0;
    double read = 0, write = 0, gpu = 0;
    quint32 flags = 0;
    quint64 swap = 0, readTotal = 0, writeTotal = 0, gpuMemory = 0;
    quint32 connections = 0;
    double receive = 0, send = 0;
    QList<DeviceUse> uses;
    quint32 openFiles = 0;  // on the volumes in `uses`
    // The graphics memory in its two parts, on all cards. Not split when the driver or an older service does not say.
    quint64 gpuReserved = 0, gpuShared = 0;
    bool gpuSplit = false;
    double memoryRead = 0;  // from `uses`: fetched from RAM, bytes per second. Known only with the flag MemoryReads
    bool operator==(const Process &) const = default;
};

struct MetricInfo {
    QString id, label, unit, access, section, source, help;
    bool operator==(const MetricInfo &) const = default;
};
using Catalogue = QHash<QString, MetricInfo>;

struct TextTable {
    QStringList columns;
    QList<QStringList> rows;
    bool cut = false;
};

const QDBusArgument &operator>>(const QDBusArgument &in, Reading &reading);
const QDBusArgument &operator>>(const QDBusArgument &in, Device &device);
const QDBusArgument &operator>>(const QDBusArgument &in, Process &process);
const QDBusArgument &operator>>(const QDBusArgument &in, MetricInfo &info);

// How one item of T is written on the bus.
template <typename T>
inline constexpr QLatin1StringView kSignature{};
template <>
inline constexpr QLatin1StringView kSignature<Reading>{"(syv)"};
template <>
inline constexpr QLatin1StringView kSignature<Device>{"(ssssa(syv))"};
template <>
inline constexpr QLatin1StringView kSignature<Process>{"(utuusssuidtddduttttudda(sddu))"};
template <>
inline constexpr QLatin1StringView kSignature<MetricInfo>{"(sssssss)"};
template <>
inline constexpr QLatin1StringView kSignature<QStringList>{"as"};

// Reads an array out of a reply; empty when the argument is something else. Another program could answer in the place of
// the service, or a service of another version: nothing is read that does not have exactly the expected form.
template <typename T>
[[nodiscard]] QList<T> readArray(const QVariant &argument)
{
    QList<T> out;
    if (argument.metaType() != QMetaType::fromType<QDBusArgument>())
        return out;
    const auto in = argument.value<QDBusArgument>();
    static_assert(!kSignature<T>.isEmpty(), "say how T is written on the bus");
    if (in.currentType() != QDBusArgument::ArrayType || in.currentSignature() != u'a' + QString(kSignature<T>))
        return out;
    in.beginArray();
    while (!in.atEnd()) {
        T item;
        in >> item;
        out.append(std::move(item));
    }
    in.endArray();
    return out;
}

}  // namespace argussweep::client
