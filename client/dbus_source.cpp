#include "client/dbus_source.h"

#include "client/dbus_calls.h"
#include "product.h"

using namespace Qt::StringLiterals;

namespace argussweep::client {
namespace {

constexpr int kTimeoutMs = 5000;
constexpr int kFirstRetryMs = 500, kLastRetryMs = 15'000;
const QString kService = QString::fromLatin1(product::kServiceName);
const QString kPath = QString::fromLatin1(product::kServicePath);
const QString kProcesses = u"processes"_s;

}  // namespace

DBusSource::DBusSource(const QDBusConnection &bus, QObject *parent)
    : MonitorSource(parent), m_bus(bus), m_watcher(kService, bus, QDBusServiceWatcher::WatchForUnregistration)
{
    m_retry.setSingleShot(true);
    m_retry.setInterval(kFirstRetryMs);
    connect(&m_retry, &QTimer::timeout, this, &DBusSource::subscribe);
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, &DBusSource::lost);
    m_bus.connect(kService, kPath, kService, u"Sampled"_s, this, SLOT(onSampled()));
}

void DBusSource::call(const QString &method, const QVariantList &arguments, QObject *context, Answer<QVariantList> answer)
{
    auto message = QDBusMessage::createMethodCall(kService, kPath, kService, method);
    message.setArguments(arguments);
    callAsync(m_bus, message, context, kTimeoutMs, std::move(answer));
}

void DBusSource::want(const QStringList &topics, int intervalMs)
{
    if (topics == m_topics && intervalMs == m_intervalMs)
        return;
    m_topics = topics;
    m_intervalMs = intervalMs;
    ++m_generation;
    m_pending = 0;
    m_subscribed = false;
    m_retry.stop();
    setSettled(std::ranges::all_of(topics, [this](const QString &topic) { return m_answered.contains(topic); }));
    if (topics.isEmpty()) {
        m_answered.clear();  // nothing is read any more: what was answered is out of date
    }
    if (topics.isEmpty())
        call(u"Unsubscribe"_s, {}, this, [](const auto &) {});
    else
        subscribe();
}

void DBusSource::subscribe()
{
    if (m_topics.isEmpty())
        return;
    if (m_catalogue.isEmpty())
        loadCatalogue();
    call(u"Subscribe"_s, {quint32(m_intervalMs), m_topics}, this, [this, generation = m_generation](const auto &reply) {
        if (generation != m_generation)
            return;
        if (reply)
            m_subscribed = true;  // readings signalled from now on include these topics
        else
            lost();
    });
}

void DBusSource::loadCatalogue()
{
    call(u"Describe"_s, {}, this, [this](const auto &reply) {
        if (!reply)
            return;
        Catalogue catalogue;
        for (MetricInfo &info : readArray<MetricInfo>(reply->value(1)))
            catalogue.insert(info.id, std::move(info));
        m_catalogue = std::move(catalogue);
        Q_EMIT catalogueChanged();
    });
}

void DBusSource::lost()
{
    if (m_topics.isEmpty())
        return;  // the service ends by itself when no one is looking
    ++m_generation;
    setState(State::Unavailable);
    m_answered.clear();
    m_subscribed = false;
    setSettled(true);  // the banner says why there is nothing
    m_pending = 0;
    if (!m_retry.isActive()) {
        m_retry.start();
        m_retry.setInterval(std::min(m_retry.interval() * 2, kLastRetryMs));
    }
}

void DBusSource::setState(State state)
{
    if (state == State::Live)
        m_retry.setInterval(kFirstRetryMs);
    if (state == m_state)
        return;
    m_state = state;
    Q_EMIT stateChanged();
}

void DBusSource::setSettled(bool settled)
{
    if (settled == m_settled)
        return;
    m_settled = settled;
    Q_EMIT settledChanged();
}

void DBusSource::onSampled()
{
    if (m_pending == 0 && !m_topics.isEmpty())
        fetch();
}

void DBusSource::fetch()
{
    QStringList deviceTopics = m_topics;
    const bool processes = deviceTopics.removeAll(kProcesses) > 0;
    const auto finish = [this, generation = m_generation](auto store) {
        ++m_pending;
        return [this, generation, store, complete = m_subscribed](const std::expected<QVariantList, SourceError> &reply) {
            if (generation != m_generation)
                return;
            m_pending = std::max(0, m_pending - 1);
            if (!reply)
                return;  // a lost service is reported by the watcher
            store(reply->value(1));
            setState(State::Live);
            if (complete && m_pending == 0) {
                m_answered = m_topics;
                setSettled(true);
            }
        };
    };
    if (!deviceTopics.isEmpty())
        call(u"GetDevices"_s, {deviceTopics}, this, finish([this](const QVariant &data) {
                 m_devices = readArray<Device>(data);
                 Q_EMIT devicesChanged();
             }));
    if (processes)
        call(u"GetProcesses"_s, {}, this, finish([this](const QVariant &data) {
                 m_processes = readArray<Process>(data);
                 Q_EMIT processesChanged();
             }));
}

void DBusSource::details(QObject *context, const ProcessKey &process, Answer<QList<Reading>> answer)
{
    call(u"GetProcessDetails"_s, {process.pid, process.start}, context, [answer = std::move(answer)](const auto &reply) {
        answer(reply.transform([](const QVariantList &arguments) { return readArray<Reading>(arguments.value(0)); }));
    });
}

void DBusSource::list(QObject *context, const ProcessKey &process, const QString &list, Answer<TextTable> answer)
{
    call(u"GetProcessList"_s, {process.pid, process.start, list}, context,
         [answer = std::move(answer)](const auto &reply) { answer(reply.transform(tableFrom)); });
}

void DBusSource::control(QObject *context, const ProcessKey &process, const QString &action, const QString &argument, Answer<bool> answer)
{
    call(u"ControlProcess"_s, {process.pid, process.start, action, argument}, context,
         [answer = std::move(answer)](const auto &reply) { answer(reply.transform([](const auto &) { return true; })); });
}

}  // namespace argussweep::client
