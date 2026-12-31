// Stands in for the desktop's notification service on the bus of a test, and remembers what it was given.
#pragma once
#include <QDBusConnection>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

namespace argussweep::test {

class NotificationServer : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
public:
    QStringList titles, lastActions;
    uint last = 0;

    // Takes the place of the desktop's notifications on the test's own bus.
    [[nodiscard]] bool start()
    {
        QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("notifications"));
        return bus.registerObject(QStringLiteral("/org/freedesktop/Notifications"), this, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals)
               && bus.registerService(QStringLiteral("org.freedesktop.Notifications"));
    }

public Q_SLOTS:
    uint Notify(const QString &, uint, const QString &, const QString &title, const QString &, const QStringList &actions, const QVariantMap &, int)
    {
        titles.append(title);
        lastActions = actions;
        return ++last;
    }
    void CloseNotification(uint) {}
    QStringList GetCapabilities() { return {QStringLiteral("actions"), QStringLiteral("body")}; }
    QString GetServerInformation(QString &vendor, QString &version, QString &specification)
    {
        vendor = version = QStringLiteral("test");
        specification = QStringLiteral("1.2");
        return QStringLiteral("test");
    }

Q_SIGNALS:
    // A button of a notification was clicked: tests send it.
    void ActionInvoked(uint id, const QString &action);
    // A notification is gone.
    void NotificationClosed(uint id, uint reason);
};

}  // namespace argussweep::test
