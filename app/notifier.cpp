#include "notifier.h"

#include "process_actions.h"

#include <KLocalizedString>
#include <KNotification>

using namespace Qt::StringLiterals;

namespace argussweep::app {
namespace {

// The names of data/app.notifyrc. System Settings lists them, so each can be silenced there.
const QString kComponent = u"argussweep"_s, kResult = u"result"_s, kNotClosed = u"notClosed"_s;

// A notification of the kind `event` from argussweep.notifyrc.
KNotification *make(const QString &event, const QString &title)
{
    auto *notification = new KNotification(event);  // deletes itself when it is closed
    notification->setComponentName(kComponent);
    notification->setTitle(title);
    return notification;
}

}  // namespace

Notifier::Notifier(const ProcessActions &actions, QObject *parent) : QObject(parent)
{
    connect(&actions, &ProcessActions::message, this, &Notifier::show);
    connect(&actions, &ProcessActions::stillRunning, this, &Notifier::offerForceQuit);
}

void Notifier::show(const QString &text) { make(kResult, text)->sendEvent(); }

void Notifier::offerForceQuit(const QString &name, const QVariantList &keys)
{
    KNotification *notification = make(kNotClosed, i18n("%1 has not closed yet", name));
    notification->setText(i18n("It may be asking to save your work."));
    connect(notification->addAction(i18n("Force quit…")), &KNotificationAction::activated, this, [this, notification, name, keys] {
        // With this, the desktop lets the window come to the front.
        qputenv("XDG_ACTIVATION_TOKEN", notification->xdgActivationToken().toUtf8());
        Q_EMIT forceQuitWanted(name, keys);
    });
    notification->sendEvent();
}

}  // namespace argussweep::app
