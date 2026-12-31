// Results of actions and questions, as notifications of the desktop: they follow its position, sound and "do not disturb".
#pragma once
#include <QObject>
#include <QVariant>
#include <qqmlintegration.h>

namespace argussweep::app {

class ProcessActions;

class Notifier : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Use Session.notifier")
public:
    explicit Notifier(const ProcessActions &actions, QObject *parent = nullptr);
    // Shows one line of text as a notification.
    Q_INVOKABLE void show(const QString &text);

Q_SIGNALS:
    // "Force quit" was clicked in the notification about a program that did not close.
    void forceQuitWanted(const QString &name, const QVariantList &keys);

private:
    // Says that a program is still running, with a button that asks for "Force quit".
    void offerForceQuit(const QString &name, const QVariantList &keys);
};

}  // namespace argussweep::app
