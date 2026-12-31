// Asynchronous calls shared by the service and the helper clients.
#pragma once
#include "client/monitor_source.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace argussweep::client {

// The error of a call, in the few kinds the app tells apart.
[[nodiscard]] inline SourceError errorFrom(const QDBusError &error)
{
    const QString name = error.name();
    if (name.endsWith(u".ProcessGone"))
        return SourceError::Gone;
    if (name.endsWith(u".NeedsAdmin"))
        return SourceError::NeedsAdmin;
    if (name.endsWith(u".Refused"))
        return SourceError::Refused;
    if (name.endsWith(u".Cancelled"))
        return SourceError::Cancelled;
    if (error.type() == QDBusError::ServiceUnknown || error.type() == QDBusError::NoReply || error.type() == QDBusError::Disconnected)
        return SourceError::Unavailable;
    return SourceError::Failed;
}

// Sends `call` and gives the reply's arguments to `answer`, in the thread of `context`.
inline void callAsync(const QDBusConnection &bus, const QDBusMessage &call, QObject *context, int timeoutMs, Answer<QVariantList> answer)
{
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, timeoutMs), context);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context, [answer = std::move(answer)](QDBusPendingCallWatcher *done) {
        done->deleteLater();
        if (done->isError())
            answer(std::unexpected(errorFrom(done->error())));
        else
            answer(done->reply().arguments());
    });
}

// A list of a process, from the three values of the answer.
[[nodiscard]] inline TextTable tableFrom(const QVariantList &arguments)
{
    TextTable table;
    table.columns = arguments.value(0).toStringList();
    table.rows = readArray<QStringList>(arguments.value(1));
    table.cut = arguments.value(2).toBool();
    return table;
}

}  // namespace argussweep::client
