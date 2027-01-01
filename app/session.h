// Puts the parts of the app together. The only object shared by all pages.
#pragma once
#include "client/admin_access.h"
#include "client/monitor_source.h"
#include "formatter.h"
#include "history.h"
#include "settings.h"

#include <QObject>
#include <QTimer>
#include <memory>
#include <qqmlintegration.h>

class QJSEngine;
class QQmlEngine;

namespace argussweep::app {

class Notifier;
class ProcessActions;
class ServiceActions;

class Session : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(QStringList topics READ topics WRITE setTopics NOTIFY topicsChanged)
    Q_PROPERTY(bool windowVisible READ windowVisible WRITE setWindowVisible NOTIFY topicsChanged)
    Q_PROPERTY(argussweep::app::Settings *settings READ settings CONSTANT)
    Q_PROPERTY(argussweep::app::Formatter *formatter READ formatter CONSTANT)
    Q_PROPERTY(argussweep::app::History *history READ history CONSTANT)
    Q_PROPERTY(argussweep::client::AdminAccess *admin READ admin CONSTANT)
    Q_PROPERTY(argussweep::app::ProcessActions *processActions READ processActions CONSTANT)
    Q_PROPERTY(argussweep::app::ServiceActions *serviceActions READ serviceActions CONSTANT)
    // How the package with the administrator helper is installed, when the starter of the app knows it.
    Q_PROPERTY(QString installCommand READ installCommand CONSTANT)
    Q_PROPERTY(argussweep::app::Notifier *notifier READ notifier CONSTANT)
    Q_PROPERTY(QVariant aboutData READ aboutData CONSTANT)
    Q_PROPERTY(int iconRevision READ iconRevision NOTIFY iconsChanged)
    Q_PROPERTY(bool kernelMemoryUnavailable READ kernelMemoryUnavailable NOTIFY devicesChanged)
    // The kinds of devices this computer has. A page for something that is not there is not offered.
    Q_PROPERTY(QStringList kinds READ kinds NOTIFY kindsChanged)
    // Counts new readings: a binding that calls text() or number() names it, and is evaluated again with each.
    Q_PROPERTY(int revision READ revision NOTIFY devicesChanged)
    // False until a list of programs has arrived: until then an empty table says nothing.
    Q_PROPERTY(bool processesKnown READ processesKnown NOTIFY processesChanged)
public:
    enum State { Connecting, Live, Unavailable };
    Q_ENUM(State)

    Session(client::MonitorSource &source, client::AdminAccess &admin, KSharedConfig::Ptr config);
    ~Session() override;
    // Made in main() before the first page. QML gets the same one.
    [[nodiscard]] static Session &instance();
    // For the QML engine: hands out the one session, which main() keeps.
    static Session *create(QQmlEngine *, QJSEngine *);

    // "Connecting" also until everything asked for at the start has been answered: an empty page would be a guess. What is
    // asked for later is filled in quietly: saying "Connecting" again would take every note away and move the page.
    [[nodiscard]] State state() const
    {
        const State state = State(int(m_source.state()));
        return state == Live && !m_complete ? Connecting : state;
    }
    [[nodiscard]] QStringList topics() const { return m_topics; }
    // What the open page shows, read on top of the hardware readings, which go on as long as the app runs.
    void setTopics(const QStringList &topics);
    [[nodiscard]] bool windowVisible() const { return m_windowVisible; }
    // For a window nobody sees, only the hardware is read: its graphs go on.
    void setWindowVisible(bool visible);

    [[nodiscard]] client::MonitorSource &source() const { return m_source; }
    [[nodiscard]] client::AdminAccess *admin() const { return &m_admin; }
    [[nodiscard]] QString installCommand() const { return qEnvironmentVariable("ARGUSSWEEP_INSTALL"); }
    [[nodiscard]] Settings *settings() const { return m_settings.get(); }
    [[nodiscard]] Formatter *formatter() const { return m_formatter.get(); }
    [[nodiscard]] History *history() const { return m_history.get(); }
    [[nodiscard]] ProcessActions *processActions() const { return m_processActions.get(); }
    [[nodiscard]] ServiceActions *serviceActions() const { return m_serviceActions.get(); }
    [[nodiscard]] Notifier *notifier() const { return m_notifier.get(); }
    [[nodiscard]] QVariant aboutData() const;
    [[nodiscard]] int iconRevision() const { return m_iconRevision; }
    [[nodiscard]] bool kernelMemoryUnavailable() const { return m_kernelMemoryUnavailable; }
    [[nodiscard]] QStringList kinds() const { return m_kinds; }
    [[nodiscard]] int revision() const { return m_revision; }
    [[nodiscard]] bool processesKnown() const { return !m_source.processes().isEmpty(); }
    // The name of an icon the user's theme has: the preferred one, else our own drawing.
    Q_INVOKABLE [[nodiscard]] QString themedIcon(const QString &preferred, const QString &fallback) const;
    // One reading as text with the user's units; empty when there is no value.
    Q_INVOKABLE [[nodiscard]] QString text(const QString &device, const QString &metric) const;
    // What a reading means, in a sentence; empty for one that is not known.
    Q_INVOKABLE [[nodiscard]] QString help(const QString &metric) const { return catalogue().value(metric).help; }
    // One reading as a number; not a number when there is no value.
    Q_INVOKABLE [[nodiscard]] double number(const QString &device, const QString &metric) const;

    [[nodiscard]] const client::Catalogue &catalogue() const { return m_source.catalogue(); }
    // What the service reports, completed with what only the administrator helper can read.
    [[nodiscard]] const QList<client::Device> &devices() const { return m_devices; }
    // One device by its id; nullptr when there is none.
    [[nodiscard]] const client::Device *device(QStringView id) const;
    // While unlocked: with what Linux shows only to the administrator about other users' programs.
    [[nodiscard]] const QList<client::Process> &processes() const { return m_adminProcesses.isEmpty() ? m_source.processes() : m_adminProcesses; }

Q_SIGNALS:
    void stateChanged();
    void topicsChanged();
    void devicesChanged();
    void processesChanged();
    void iconsChanged();
    void kindsChanged();

private:
    // Tells the source what to read now.
    void applyTopics();
    // Now and then: reads the fans and board sensors too, to know which parts this computer has.
    void lookAround();
    // Remembers the kinds that were found, and leaves out the sensors again if the computer has none.
    void finishLook();
    // Puts the service's devices and the administrator helper's readings together.
    void mergeDevices();
    // Asks the administrator helper for what only it can read of the hardware.
    void refreshHardware();
    // Takes the new process list; while unlocked, the helper's more complete one.
    void refreshProcesses();

    client::MonitorSource &m_source;
    client::AdminAccess &m_admin;
    std::unique_ptr<Settings> m_settings;
    std::unique_ptr<Formatter> m_formatter;
    std::unique_ptr<History> m_history;
    std::unique_ptr<ProcessActions> m_processActions;
    std::unique_ptr<ServiceActions> m_serviceActions;
    std::unique_ptr<Notifier> m_notifier;
    QTimer m_adminTimer;  // readings from the administrator helper
    QTimer m_lookTimer;   // for parts that were plugged in or taken away
    QStringList m_topics, m_kinds;
    QList<client::Device> m_devices, m_power, m_kernelCaches;
    // The helper's last answer about package power, for what to say while there is no value.
    client::ReadingStatus m_powerStatus = client::ReadingStatus::Waiting;
    bool m_kernelMemoryUnavailable = false;
    QList<client::Process> m_adminProcesses;
    quint64 m_adminGeneration = 0;
    int m_iconRevision = 0;
    bool m_askingHardware = false;
    bool m_askingKernel = false;
    bool m_askingProcesses = false;
    bool m_windowVisible = true;
    bool m_looking = false;
    bool m_unanswered = false;  // a source such as BlueZ was asked and has not answered yet
    bool m_complete = false;    // everything asked for at the start has been answered
    int m_revision = 0;
};

}  // namespace argussweep::app
