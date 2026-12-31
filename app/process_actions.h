// Quit, pause and so on, for one process or all processes of an app.
#pragma once
#include "client/monitor_source.h"

#include <QObject>
#include <QVariant>
#include <memory>
#include <qqmlintegration.h>

namespace argussweep::app {

// Makes a process key from what QML hands over: {pid, start}.
[[nodiscard]] client::ProcessKey keyFrom(const QVariantMap &map);

class ProcessActions : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Use Session.processActions")
public:
    // Tries as the user first. Only when Linux refuses, the helper is asked, which shows the password window.
    ProcessActions(client::MonitorSource &user, client::ProcessAccess &admin, QObject *parent = nullptr);

    // `keys` from ProcessModel::keysOf. `action` as in core/process/control.h.
    Q_INVOKABLE void run(const QString &name, const QVariantList &keys, const QString &action, const QString &argument = {});

Q_SIGNALS:
    // Something to tell the user: what was done, or why it was not.
    void message(const QString &text);
    // Was asked to quit some seconds ago and is still there. The window offers "Force quit".
    void stillRunning(const QString &name, const QVariantList &keys);

private:
    struct Job;
    // The processes that started the others. They close their own helpers in the right order when asked to quit.
    [[nodiscard]] QVariantList mainProcesses(const QVariantList &keys) const;
    // Does the action to one process. Refused for the user: tries once more through the helper.
    void runOne(const std::shared_ptr<Job> &job, const client::ProcessKey &key, client::ProcessAccess &access);
    // Every process has answered: tells the user the result in one message.
    void finished(const Job &job);
    // Some time after "Quit": reports the processes that are still there.
    void checkGone(const QString &name, const QVariantList &keys);

    client::MonitorSource &m_user;
    client::ProcessAccess &m_admin;
};

}  // namespace argussweep::app
