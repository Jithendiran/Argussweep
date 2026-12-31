// Starting, stopping, restarting and continuing services. Only asks systemd, which itself asks for the administrator's
// password when the service belongs to the computer.
#pragma once
#include <QObject>
#include <QString>
#include <qqmlintegration.h>

namespace argussweep::app {

class ServiceActions : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Use Session.serviceActions")
public:
    using QObject::QObject;
    // `verb`: start, stop, restart or continue (of one that is paused); anything else does nothing.
    // `scope`: "user" for a service of the signed-in user, else one of the computer.
    Q_INVOKABLE void run(const QString &name, const QString &scope, const QString &verb);

Q_SIGNALS:
    void message(const QString &text);  // how it went, for the user
};

}  // namespace argussweep::app
