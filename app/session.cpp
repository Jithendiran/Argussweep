#include "session.h"

#include "notifier.h"
#include "process_actions.h"
#include "service_actions.h"

#include <KAboutData>
#include <KIconLoader>
#include <QIcon>
#include <QQmlEngine>
#include <algorithm>
#include <chrono>

using namespace Qt::StringLiterals;

namespace argussweep::app {
namespace {

constexpr int kAdminRefreshMs = 2000;  // the helper itself reads no more than once a second
Session *s_instance = nullptr;

// The devices of every part, read as long as the app runs: its graphs go on whatever is looked at, and a page is complete
// the moment it opens.
const QStringList kAlwaysRead{u"cpu"_s,  u"memory"_s, u"gpu"_s,    u"npu"_s,       u"storage"_s,   u"network"_s, u"power"_s,
                              u"usb"_s, u"media"_s,  u"kernel"_s, u"connected"_s, u"bluetooth"_s, u"health"_s,  u"system"_s};
// Fans and board sensors take long to read: read only when the computer has some, which is looked up now and then.
constexpr int kLookAgainMs = 60'000;

}  // namespace

Session::Session(client::MonitorSource &source, client::AdminAccess &admin, KSharedConfig::Ptr config)
    : m_source(source), m_admin(admin), m_settings(std::make_unique<Settings>(config)), m_formatter(std::make_unique<Formatter>(*m_settings)),
      m_history(std::make_unique<History>(source, *m_settings)),
      m_processActions(std::make_unique<ProcessActions>(source, admin)),
      m_serviceActions(std::make_unique<ServiceActions>()), m_notifier(std::make_unique<Notifier>(*m_processActions))
{
    Q_ASSERT(s_instance == nullptr);
    s_instance = this;
    connect(KIconLoader::global(), &KIconLoader::iconChanged, this, [this] {
        ++m_iconRevision;
        Q_EMIT iconsChanged();
    });
    connect(m_serviceActions.get(), &ServiceActions::message, m_notifier.get(), &Notifier::show);
    connect(&source, &client::MonitorSource::stateChanged, this, &Session::stateChanged);
    connect(&source, &client::MonitorSource::settledChanged, this, [this] {
        finishLook();
        Q_EMIT stateChanged();
    });
    connect(&source, &client::MonitorSource::devicesChanged, this, &Session::mergeDevices);
    connect(&source, &client::MonitorSource::processesChanged, this, &Session::refreshProcesses);
    connect(&source, &client::MonitorSource::catalogueChanged, this, &Session::devicesChanged);
    connect(m_settings.get(), &Settings::changed, this, &Session::applyTopics);
    const auto lockAfter = [this] { m_admin.setLockAfter(std::chrono::minutes(m_settings->lockMinutes())); };
    lockAfter();
    connect(m_settings.get(), &Settings::lockMinutesChanged, this, lockAfter);
    m_lookTimer.setInterval(kLookAgainMs);
    connect(&m_lookTimer, &QTimer::timeout, this, &Session::lookAround);
    m_adminTimer.setInterval(kAdminRefreshMs);
    connect(&m_adminTimer, &QTimer::timeout, this, &Session::refreshHardware);
    connect(&admin, &client::AdminAccess::unlockedChanged, this, [this] {
        ++m_adminGeneration;
        // Locked means gone from memory too, not only from the screen. The processor power needs no unlock.
        if (!m_admin.unlocked()) {
            m_adminProcesses.clear();
            m_kernelCaches.clear();
            mergeDevices();
        }
        Q_EMIT processesChanged();
    });
}

Session::~Session() { s_instance = nullptr; }

Session &Session::instance()
{
    Q_ASSERT(s_instance != nullptr);
    return *s_instance;
}

Session *Session::create(QQmlEngine *, QJSEngine *)
{
    QQmlEngine::setObjectOwnership(s_instance, QQmlEngine::CppOwnership);
    return s_instance;
}

void Session::setTopics(const QStringList &topics)
{
    if (topics == m_topics)
        return;
    m_topics = topics;
    ++m_adminGeneration;
    if (!m_topics.contains(u"kernel"_s))
        m_kernelCaches.clear();
    applyTopics();
    Q_EMIT topicsChanged();
}

void Session::setWindowVisible(bool visible)
{
    if (visible == m_windowVisible)
        return;
    m_windowVisible = visible;
    ++m_adminGeneration;
    applyTopics();
    Q_EMIT topicsChanged();
}

void Session::applyTopics()
{
    if (!m_lookTimer.isActive()) {
        m_looking = true;  // at the start
        m_lookTimer.start();
    }
    QStringList wanted = kAlwaysRead;
    if (m_looking || m_kinds.contains(u"sensor"_s) || m_kinds.contains(u"part-sensor"_s))
        wanted.append(u"sensors"_s);
    // What only the open page shows, such as the list of programs, is read only while it is seen.
    if (m_windowVisible)
        wanted.append(m_topics);
    // The same set in the same order: going from page to page then asks the service for nothing new.
    wanted.sort();
    wanted.removeDuplicates();
    m_source.want(wanted, m_settings->intervalMs());
    Q_EMIT stateChanged();
    if (!m_adminTimer.isActive())
        m_adminTimer.start();
    refreshHardware();
}

void Session::lookAround()
{
    m_looking = true;
    applyTopics();
    finishLook();  // when nothing more had to be asked for, the answers are there already
}

void Session::finishLook()
{
    if (!m_looking || !m_source.settled() || m_unanswered || m_source.state() != client::MonitorSource::State::Live)
        return;
    QStringList kinds;
    for (const client::Device &device : m_source.devices())
        if (!kinds.contains(device.kind))
            kinds.append(device.kind);
    kinds.sort();
    m_looking = false;
    m_complete = true;
    applyTopics();
    if (std::exchange(m_kinds, kinds) != kinds)
        Q_EMIT kindsChanged();
}

void Session::refreshHardware()
{
    if (!m_askingHardware) {
        m_askingHardware = true;
        m_admin.hardware(this, [this, generation = m_adminGeneration](const auto &answer) {
            m_askingHardware = false;
            if (generation != m_adminGeneration)
                return;
            m_power = answer.value_or(QList<client::Device>());
            m_powerStatus = answer ? client::ReadingStatus::Unsupported : client::ReadingStatus::Failed;
            const auto cpu = std::ranges::find(m_power, u"cpu-power"_s, &client::Device::kind);
            m_history->recordPackagePower(cpu == m_power.end() ? nullptr : cpu->find(u"cpu.power"));
            mergeDevices();
        });
    }
    // The kinds of kernel memory are protected: asked only while unlocked.
    if (!m_askingKernel && m_windowVisible && m_topics.contains(u"kernel"_s) && m_admin.unlocked()) {
        m_askingKernel = true;
        m_admin.kernelMemory(this, [this, generation = m_adminGeneration](const auto &answer) {
            m_askingKernel = false;
            if (generation != m_adminGeneration)
                return;
            m_kernelCaches = answer.value_or(QList<client::Device>());
            m_kernelMemoryUnavailable = !answer;
            mergeDevices();
        });
    }
}

void Session::refreshProcesses()
{
    if (!m_admin.unlocked()) {
        Q_EMIT processesChanged();
        return;
    }
    if (m_askingProcesses || !m_windowVisible || !m_topics.contains(u"processes"_s))
        return;  // a slow answer skips a reading instead of queueing questions
    m_askingProcesses = true;
    m_admin.processes(this, m_topics.contains(u"memory-reads"_s), [this, generation = m_adminGeneration](const auto &answer) {
        m_askingProcesses = false;
        if (generation != m_adminGeneration)
            return;
        // The first list has no speeds yet: until the second one, the user's own list is better.
        const bool ready = answer
                           && std::ranges::any_of(*answer, [](const client::Process &process) { return (process.flags & client::RatesWaiting) == 0; });
        m_adminProcesses = ready ? *answer : QList<client::Process>();
        Q_EMIT processesChanged();
    });
}

void Session::mergeDevices()
{
    m_devices = m_source.devices();
    m_devices.append(m_kernelCaches);
    // Linux lets only root read the package power: the helper's value takes the place of "administrator only".
    const auto cpu = std::ranges::find(m_devices, u"cpu"_s, &client::Device::id);
    if (cpu != m_devices.end())
        for (client::Reading &reading : cpu->readings) {
            if (reading.id != u"cpu.power" || reading.status != client::ReadingStatus::NeedsAdmin)
                continue;
            reading.status = m_powerStatus;
            for (const client::Device &power : std::as_const(m_power))
                if (const client::Reading *better = power.find(reading.id)) {
                    reading = *better;
                    break;
                }
        }
    ++m_revision;
    Q_EMIT devicesChanged();
    const bool unanswered = std::ranges::any_of(m_devices, [](const client::Device &device) {
        return device.kind.endsWith(u"-status") && std::ranges::any_of(device.readings, [](const client::Reading &reading) { return reading.status == client::ReadingStatus::Waiting; });
    });
    if (std::exchange(m_unanswered, unanswered) != unanswered) {
        finishLook();
        Q_EMIT stateChanged();
    }
}

QString Session::text(const QString &device, const QString &metric) const
{
    const client::Device *const from = this->device(device);
    const client::Reading *const reading = from == nullptr ? nullptr : from->find(metric);
    if (reading == nullptr || reading->status != client::ReadingStatus::Ok)
        return {};
    return client::formatReading(*reading, catalogue().value(metric), m_settings->units());
}

double Session::number(const QString &device, const QString &metric) const
{
    const client::Device *const from = this->device(device);
    const client::Reading *const reading = from == nullptr ? nullptr : from->find(metric);
    if (reading == nullptr || reading->status != client::ReadingStatus::Ok || reading->value.typeId() != QMetaType::Double)
        return qQNaN();
    return reading->value.toDouble();
}

const client::Device *Session::device(QStringView id) const
{
    const auto found = std::ranges::find(m_devices, id, &client::Device::id);
    return found == m_devices.cend() ? nullptr : &*found;
}

QVariant Session::aboutData() const { return QVariant::fromValue(KAboutData::applicationData()); }

QString Session::themedIcon(const QString &preferred, const QString &fallback) const
{
    if (QIcon::hasThemeIcon(preferred))
        return preferred;
    return QIcon::hasThemeIcon(fallback) ? fallback : QStringLiteral("application-x-executable");
}

}  // namespace argussweep::app
