#include "history.h"

#include "core/constants.h"

#include <algorithm>
#include <cmath>

namespace argussweep::app {
namespace {
constexpr qint64 kForgetMs = qint64(kMaxRateGapSeconds * 1000);
const auto kPackagePower = std::make_pair(QStringLiteral("cpu"), QStringLiteral("cpu.power"));
// Hundreds of each, and no graph shows one.
constexpr QStringView kNoGraph[] = {u"service", u"kernel-module", u"kernel-cache", u"drive-value", u"pci", u"usb"};
}

History::History(const client::MonitorSource &source, const Settings &settings, QObject *parent)
    : QObject(parent), m_source(source), m_settings(settings)
{
    m_clock.start();
    connect(&source, &client::MonitorSource::devicesChanged, this, &History::record);
}

void History::record()
{
    m_now = m_clock.elapsed();
    for (const client::Device &device : m_source.devices()) {
        if (std::ranges::find(kNoGraph, QStringView(device.kind)) != std::end(kNoGraph))
            continue;
        for (const client::Reading &reading : device.readings)
            if (reading.status == client::ReadingStatus::Ok)
                append({device.id, reading.id}, reading);
    }
    finishFrame();
}

void History::append(const Key &key, const client::Reading &reading)
{
    if (reading.value.typeId() != QMetaType::Double)
        return;
    const float value = float(reading.value.toDouble());
    if (!std::isfinite(value))
        return;
    Series &series = m_series[key];
    if (!series.empty() && series.back().ms == m_now) {
        series.back().value = value;
        return;
    }
    if (!series.empty() && m_now - series.back().ms > kForgetMs)
        series.clear();
    // One number for each refresh interval. Readings can come sooner, after a change of page or when another program
    // asks the service too: the newest one is then moved, until it is far enough from the one before it.
    const qint64 interval = m_settings.intervalMs();
    if (series.size() > 1 && series.back().ms - series[series.size() - 2].ms < interval * 4 / 5)
        series.back() = {m_now, value};
    else
        series.push_back({m_now, value});
    // As many as fit in the chosen time, both ends counted, and never more: 31 for one minute at 2 seconds.
    const auto most = size_t(keptMs() / interval) + 1;
    while (series.size() > most || m_now - series.front().ms > keptMs() + interval / 2)
        series.pop_front();
}

void History::finishFrame()
{
    m_series.removeIf([this](const auto &item) { return m_now - item.value().back().ms > kForgetMs; });
    Q_EMIT changed();
}

void History::recordPackagePower(const client::Reading *reading)
{
    if (reading == nullptr || reading->status != client::ReadingStatus::Ok) {
        if (m_series.remove(kPackagePower))
            Q_EMIT changed();
        return;
    }
    m_now = m_clock.elapsed();
    append(kPackagePower, *reading);
    finishFrame();
}

QList<QPointF> History::samples(const QString &device, const QString &metric, int seconds) const
{
    QList<QPointF> out;
    const auto found = m_series.constFind({device, metric});
    if (found == m_series.cend())
        return out;
    const qint64 range = std::clamp(seconds, 0, Settings::kMaxHistorySeconds) * 1000;
    // Of the whole history, the oldest one may be a little older: a timer is never exact, and the line reaches the edge.
    const qint64 late = range >= keptMs() ? m_settings.intervalMs() / 2 : 0;
    const auto first = std::lower_bound(found->begin(), found->end(), m_now - range - late,
                                        [](const Sample &sample, qint64 ms) { return sample.ms < ms; });
    out.reserve(std::distance(first, found->end()));
    for (auto sample = first; sample != found->end(); ++sample)
        out.append(QPointF(qreal(m_now - sample->ms), sample->value));
    return out;
}

}  // namespace argussweep::app
