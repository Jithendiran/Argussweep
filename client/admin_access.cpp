#include "client/admin_access.h"

#include "client/dbus_calls.h"
#include "product.h"

#include <KLocalizedString>
#include <QDBusConnectionInterface>
#include <sys/prctl.h>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace argussweep::client {
namespace {

constexpr int kPolkitTimeoutMs = 5000;
constexpr int kPasswordTimeoutMs = 120'000;  // time to type a password
const QString kService = QString::fromLatin1(product::kHelperName);
const QString kPath = QString::fromLatin1(product::kHelperPath);

struct TemporaryPermission {
    QString id, action;
};
}  // namespace
template <>
inline constexpr QLatin1StringView kSignature<TemporaryPermission>{"(ss(sa{sv})tt)"};
namespace {
const QDBusArgument &operator>>(const QDBusArgument &in, TemporaryPermission &item)
{
    // (ss(sa{sv})tt): id, action, for whom, since, until
    QString kind;
    QVariantMap details;
    quint64 since = 0, until = 0;
    in.beginStructure();
    in >> item.id >> item.action;
    in.beginStructure();
    in >> kind >> details;
    in.endStructure();
    in >> since >> until;
    in.endStructure();
    return in;
}

// Why the helper did not do it, for the user.
QString reasonText(SourceError error)
{
    switch (error) {
    case SourceError::Unavailable: return i18n("The administrator helper does not answer.");
    case SourceError::NeedsAdmin: return i18n("Administrator access was not given.");
    default: return i18n("Administrator access did not work.");
    }
}

}  // namespace

AdminAccess::AdminAccess(const QDBusConnection &systemBus, QObject *parent) : QObject(parent), m_bus(systemBus)
{
    m_autoLock.setSingleShot(true);
    connect(&m_autoLock, &QTimer::timeout, this, &AdminAccess::lock);
    m_countdown.setInterval(1s);
    connect(&m_countdown, &QTimer::timeout, this, &AdminAccess::secondsLeftChanged);
}

int AdminAccess::secondsLeft() const
{
    // Rounded up: "0:00" means locked.
    return m_autoLock.isActive() ? int(std::chrono::ceil<std::chrono::seconds>(m_autoLock.remainingTimeAsDuration()).count()) : 0;
}

void AdminAccess::setLockAfter(std::chrono::seconds time)
{
    m_lockAfter = time;
    if (m_unlocked) {
        m_autoLock.start(m_lockAfter);
        Q_EMIT secondsLeftChanged();
    }
}

void AdminAccess::call(const QString &method, const QVariantList &arguments, QObject *context, Answer<QVariantList> answer, Window window)
{
    auto message = QDBusMessage::createMethodCall(kService, kPath, kService, method);
    message.setArguments(arguments);
    message.setInteractiveAuthorizationAllowed(window == Window::MayAsk);
    callAsync(m_bus, message, context, window == Window::MayAsk ? kPasswordTimeoutMs : kPolkitTimeoutMs, std::move(answer));
}

void AdminAccess::unlock()
{
    if (m_unlocked || m_asking)
        return;
    setAsking(true);
    call(u"Unlock"_s, {}, this, [this](const auto &reply) {
        setAsking(false);
        if (reply) {
            // From now on this program holds what only the administrator may see. Other programs of the same user may no
            // longer look into its memory or take it over with a debugger; also after "Lock", as old values can remain.
            (void)::prctl(PR_SET_DUMPABLE, 0);
            setUnlocked(true);
        } else if (reply.error() == SourceError::Unavailable && !installed())
            Q_EMIT helperMissing();
        else if (reply.error() != SourceError::Cancelled)  // who closed the password window knows it
            Q_EMIT refused(reasonText(reply.error()));
    });
}

bool AdminAccess::installed() const
{
    const QDBusConnectionInterface *const bus = m_bus.interface();
    return bus != nullptr && (bus->isServiceRegistered(kService) || bus->activatableServiceNames().value().contains(kService));
}

void AdminAccess::lock()
{
    if (!m_unlocked)
        return;
    setUnlocked(false);
    takePermissionBack();
}

// polkit remembers a password for a few minutes. Without this, "Lock" would only hide the values.
void AdminAccess::takePermissionBack()
{
    const QString session = qEnvironmentVariable("XDG_SESSION_ID");
    const auto polkit = [this](const QString &method, const QVariantList &arguments, Answer<QVariantList> answer) {
        const QString name = u"org.freedesktop.PolicyKit1"_s;
        auto message = QDBusMessage::createMethodCall(name, u"/org/freedesktop/PolicyKit1/Authority"_s, name + u".Authority"_s, method);
        message.setArguments(arguments);
        callAsync(m_bus, message, this, kPolkitTimeoutMs, std::move(answer));
    };
    QDBusArgument subject;
    subject.beginStructure();
    subject << u"unix-session"_s << QVariantMap{{u"session-id"_s, session}};
    subject.endStructure();
    polkit(u"EnumerateTemporaryAuthorizations"_s, {QVariant::fromValue(subject)}, [polkit](const auto &reply) {
        if (!reply)
            return;
        for (const TemporaryPermission &item : readArray<TemporaryPermission>(reply->value(0)))
            if (item.action.startsWith(kService))
                polkit(u"RevokeTemporaryAuthorizationById"_s, {item.id}, [](const auto &) {});
    });
}

void AdminAccess::setUnlocked(bool unlocked)
{
    if (unlocked) {
        m_autoLock.start(m_lockAfter);
        m_countdown.start();
    } else {
        m_autoLock.stop();
        m_countdown.stop();
    }
    Q_EMIT secondsLeftChanged();
    if (std::exchange(m_unlocked, unlocked) != unlocked) {
        ++m_generation;
        Q_EMIT unlockedChanged();
    }
}

void AdminAccess::setAsking(bool asking)
{
    if (std::exchange(m_asking, asking) != asking)
        Q_EMIT askingChanged();
}

void AdminAccess::details(QObject *context, const ProcessKey &process, Answer<QList<Reading>> answer)
{
    call(u"GetProcessDetails"_s, {process.pid, process.start}, context, [answer = std::move(answer)](const auto &reply) {
        answer(reply.transform([](const QVariantList &arguments) { return readArray<Reading>(arguments.value(0)); }));
    });
}

void AdminAccess::list(QObject *context, const ProcessKey &process, const QString &list, Answer<TextTable> answer)
{
    call(u"GetProcessList"_s, {process.pid, process.start, list}, context,
         [answer = std::move(answer)](const auto &reply) { answer(reply.transform(tableFrom)); });
}

void AdminAccess::control(QObject *context, const ProcessKey &process, const QString &action, const QString &argument, Answer<bool> answer)
{
    call(u"ControlProcess"_s, {process.pid, process.start, action, argument}, context,
         [answer = std::move(answer)](const auto &reply) { answer(reply.transform([](const auto &) { return true; })); });
}

}  // namespace argussweep::client
