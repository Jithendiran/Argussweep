#include "client/types.h"

#include <QDBusVariant>
#include <algorithm>

namespace argussweep::client {

const Reading *Device::find(QStringView metric) const
{
    const auto found = std::ranges::find(readings, metric, &Reading::id);
    return found == readings.cend() ? nullptr : &*found;
}

const QDBusArgument &operator>>(const QDBusArgument &in, Reading &reading)
{
    uchar status = 0;
    QDBusVariant value;
    in.beginStructure();
    in >> reading.id >> status >> value;
    in.endStructure();
    // A newer service may know more reasons than this program.
    reading.status = status <= uchar(ReadingStatus::Failed) ? ReadingStatus(status) : ReadingStatus::Failed;
    reading.value = value.variant();
    return in;
}

const QDBusArgument &operator>>(const QDBusArgument &in, Device &device)
{
    in.beginStructure();
    in >> device.id >> device.kind >> device.parent >> device.name;
    in.beginArray();
    while (!in.atEnd()) {
        Reading reading;
        in >> reading;
        device.readings.append(std::move(reading));
    }
    in.endArray();
    in.endStructure();
    return in;
}

const QDBusArgument &operator>>(const QDBusArgument &in, Process &p)
{
    in.beginStructure();
    in >> p.key.pid >> p.key.start >> p.parent >> p.user >> p.name >> p.app >> p.state >> p.threads >> p.nice >> p.cpu >> p.memory >> p.read
        >> p.write >> p.gpu >> p.flags >> p.swap >> p.readTotal >> p.writeTotal >> p.gpuMemory >> p.connections >> p.receive >> p.send;
    p.uses.clear();
    p.openFiles = 0;
    p.memoryRead = 0;
    p.gpuReserved = p.gpuShared = 0;
    p.gpuSplit = false;
    in.beginArray();
    while (!in.atEnd()) {
        DeviceUse use;
        in.beginStructure();
        in >> use.device >> use.first >> use.second >> use.count;
        in.endStructure();
        if (use.device.startsWith(u"volume:"))
            p.openFiles += use.count;
        else if (use.device == u"memory")
            p.memoryRead = use.first;
        else if (use.device.startsWith(u"gpu-memory:")) {
            p.gpuSplit = true;
            p.gpuReserved += quint64(use.first);
            p.gpuShared += quint64(use.second);
        }
        p.uses.append(std::move(use));
    }
    in.endArray();
    in.endStructure();
    return in;
}

const QDBusArgument &operator>>(const QDBusArgument &in, MetricInfo &info)
{
    in.beginStructure();
    in >> info.id >> info.label >> info.unit >> info.access >> info.section >> info.source >> info.help;
    in.endStructure();
    return in;
}

}  // namespace argussweep::client
