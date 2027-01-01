// The last few minutes of each number, only for the moving graphs. One number for each refresh interval, so that how
// many there are is fixed by the two settings. Kept in memory while the app runs, never saved.
#pragma once
#include "client/monitor_source.h"
#include "settings.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointF>
#include <deque>
#include <qqmlintegration.h>

namespace argussweep::app {

class History : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Use Session.history")
    // The moment the ages of samples() are counted from, in milliseconds: for graphs that move between readings.
    Q_PROPERTY(double now READ now NOTIFY changed)
public:
    // Keeps as many seconds as the user chose: older numbers are let go, so that they take no memory.
    History(const client::MonitorSource &source, const Settings &settings, QObject *parent = nullptr);
    // Oldest first. Each point holds the sample's age in milliseconds and its measured value.
    Q_INVOKABLE [[nodiscard]] QList<QPointF> samples(const QString &device, const QString &metric, int seconds) const;
    [[nodiscard]] double now() const { return double(m_now); }
    // The processor's power comes from the administrator helper, not from the source. nullptr: there is none now.
    void recordPackagePower(const client::Reading *reading);

Q_SIGNALS:
    void changed();

private:
    struct Sample {
        qint64 ms;
        float value;
    };
    using Series = std::deque<Sample>;
    using Key = std::pair<QString, QString>;
    // Adds the newest number of every device.
    void record();
    // Adds one number to its graph, and lets go of what is too old.
    void append(const Key &key, const client::Reading &reading);
    // Forgets what is no longer read, then tells the graphs.
    void finishFrame();
    // How long numbers are kept, in milliseconds.
    [[nodiscard]] qint64 keptMs() const { return qint64(m_settings.historySeconds()) * 1000; }

    const client::MonitorSource &m_source;
    const Settings &m_settings;
    QElapsedTimer m_clock;
    qint64 m_now = 0;  // only moves when samples arrive, including while a graph is hidden
    QHash<Key, Series> m_series;
};

}  // namespace argussweep::app
