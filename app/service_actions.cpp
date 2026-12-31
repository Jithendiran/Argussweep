#include "service_actions.h"

#include <KLocalizedString>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

namespace argussweep::app {
namespace {

constexpr int kPasswordTimeoutMs = 120'000;

struct Verb {
    QLatin1StringView name, method;
    bool hasMode;  // systemd wants to know what to do with other jobs of the service
};
constexpr std::array kVerbs{Verb{"start"_L1, "StartUnit"_L1, true}, Verb{"stop"_L1, "StopUnit"_L1, true}, Verb{"restart"_L1, "RestartUnit"_L1, true},
                            Verb{"continue"_L1, "ThawUnit"_L1, false}};

}  // namespace

void ServiceActions::run(const QString &name, const QString &scope, const QString &verb)
{
    const auto known = std::ranges::find_if(kVerbs, [&](const Verb &each) { return each.name == verb; });
    if (known == kVerbs.end() || name.isEmpty())
        return;
    auto call = QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1"_s, u"org.freedesktop.systemd1.Manager"_s, known->method);
    call.setArguments(known->hasMode ? QVariantList{name, u"replace"_s} : QVariantList{name});
    call.setInteractiveAuthorizationAllowed(true);
    const QDBusConnection bus = scope == u"user" ? QDBusConnection::sessionBus() : QDBusConnection::systemBus();
    auto *const watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, kPasswordTimeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, name](QDBusPendingCallWatcher *done) {
        done->deleteLater();
        Q_EMIT message(done->isError() ? i18n("%1 was not changed: %2", name, done->error().message()) : i18n("Asked systemd to change %1", name));
    });
}

}  // namespace argussweep::app
