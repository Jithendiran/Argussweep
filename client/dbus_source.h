// MonitorSource over the service io.github.jithendiran.Argussweep.Monitor1. Connects again by itself when the service ends.
#pragma once
#include "client/monitor_source.h"

#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QTimer>

namespace argussweep::client {

class DBusSource final : public MonitorSource {
    Q_OBJECT
public:
    explicit DBusSource(const QDBusConnection &bus, QObject *parent = nullptr);

    void want(const QStringList &topics, int intervalMs) override;
    [[nodiscard]] State state() const override { return m_state; }
    [[nodiscard]] bool settled() const override { return m_settled; }
    [[nodiscard]] const Catalogue &catalogue() const override { return m_catalogue; }
    [[nodiscard]] const QList<Device> &devices() const override { return m_devices; }
    [[nodiscard]] const QList<Process> &processes() const override { return m_processes; }

    void details(QObject *context, const ProcessKey &process, Answer<QList<Reading>> answer) override;
    void list(QObject *context, const ProcessKey &process, const QString &list, Answer<TextTable> answer) override;
    void control(QObject *context, const ProcessKey &process, const QString &action, const QString &argument, Answer<bool> answer) override;

private Q_SLOTS:
    void onSampled();

private:
    // Asks the service without waiting for the answer.
    void call(const QString &method, const QVariantList &arguments, QObject *context, Answer<QVariantList> answer);
    // Tells the service what is wanted, which also starts it.
    void subscribe();
    // Gets the names, units and explanations of all readings, once.
    void loadCatalogue();
    // Gets the newest devices and processes of the wanted topics.
    void fetch();
    // Changes the state and says so, when it is another one.
    void setState(State state);
    // Changes whether everything wanted was answered, and says so, when it is different.
    void setSettled(bool settled);
    // The service is gone or does not answer: tries again after a while, each time a little later.
    void lost();

    QDBusConnection m_bus;
    QDBusServiceWatcher m_watcher;
    QTimer m_retry;
    State m_state = State::Connecting;
    QStringList m_topics;
    QStringList m_answered;     // topics the last complete answer was about
    bool m_subscribed = false;  // the service knows the present wish
    bool m_settled = true;
    int m_intervalMs = 0;
    int m_pending = 0;         // fetches on their way; a slow window skips readings instead of queueing them
    quint64 m_generation = 0;  // answers to questions asked before the last change of topics are ignored
    Catalogue m_catalogue;
    QList<Device> m_devices;
    QList<Process> m_processes;
};

}  // namespace argussweep::client
