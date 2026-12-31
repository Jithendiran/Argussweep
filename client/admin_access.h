// Readings and actions that need administrator access, through io.github.jithendiran.Argussweep.Helper1.
// The system shows its own password window; this program never sees the password.
// The app talks to the helper itself, not through the user's service: otherwise every other program of the user could
// use the permission that was given to this window.
#pragma once
#include "client/monitor_source.h"

#include <QDBusConnection>
#include <QTimer>
#include <chrono>

namespace argussweep::client {

class AdminAccess final : public QObject, public ProcessAccess {
    Q_OBJECT
    Q_PROPERTY(bool unlocked READ unlocked NOTIFY unlockedChanged)
    Q_PROPERTY(bool asking READ asking NOTIFY askingChanged)
    Q_PROPERTY(int secondsLeft READ secondsLeft NOTIFY secondsLeftChanged)  // until it locks by itself; 0 while locked
public:
    explicit AdminAccess(const QDBusConnection &systemBus, QObject *parent = nullptr);

    [[nodiscard]] bool unlocked() const { return m_unlocked; }
    [[nodiscard]] bool asking() const { return m_asking; }
    [[nodiscard]] int secondsLeft() const;
    // How long protected details stay open. While they are open, the new time starts now.
    void setLockAfter(std::chrono::seconds time);
    // Asks for the administrator's password, in the system's own window.
    Q_INVOKABLE void unlock();
    // Hides protected details and gives the permission back.
    Q_INVOKABLE void lock();

    void details(QObject *context, const ProcessKey &process, Answer<QList<Reading>> answer) override;
    void list(QObject *context, const ProcessKey &process, const QString &list, Answer<TextTable> answer) override;
    void control(QObject *context, const ProcessKey &process, const QString &action, const QString &argument, Answer<bool> answer) override;
    // Readings of the computer itself: the helper gives them without a password, locked or not.
    void hardware(QObject *context, Answer<QList<Device>> answer) { open(QStringLiteral("GetHardware"), context, std::move(answer)); }
    // The kinds of memory Linux uses for itself. Needs the password, like the processes: asked only while unlocked.
    void kernelMemory(QObject *context, Answer<QList<Device>> answer) { background(QStringLiteral("GetKernelMemory"), context, std::move(answer)); }
    // Asked again and again while unlocked. It never opens a password window: when the permission has run out, it locks.
    // `memoryReads`: also what each process fetches from RAM.
    void processes(QObject *context, bool memoryReads, Answer<QList<Process>> answer)
    {
        background(memoryReads ? QStringLiteral("GetProcessesWithMemoryReads") : QStringLiteral("GetProcesses"), context, std::move(answer));
    }

Q_SIGNALS:
    void unlockedChanged();
    void askingChanged();
    void secondsLeftChanged();
    void refused(const QString &reason);  // for the user
    void helperMissing();                 // the package with the helper is not installed

private:
    enum class Window { MayAsk, Never };
    // Asks the helper. `window`: whether the system may ask for the password.
    void call(const QString &method, const QVariantList &arguments, QObject *context, Answer<QVariantList> answer, Window window = Window::MayAsk);
    // Asks a question that needs no permission.
    template <typename T>
    void open(const QString &method, QObject *context, Answer<QList<T>> answer)
    {
        call(method, {}, context, [answer = std::move(answer)](const auto &reply) {
            answer(reply.transform([](const QVariantList &arguments) { return readArray<T>(arguments.value(0)); }));
        }, Window::Never);
    }
    // Asks a question that needs the permission given before. An answer from before the last lock is dropped.
    template <typename T>
    void background(const QString &method, QObject *context, Answer<QList<T>> answer)
    {
        call(method, {}, context, [this, generation = m_generation, answer = std::move(answer)](const auto &reply) {
            if (generation != m_generation) {
                answer(std::unexpected(SourceError::Cancelled));
                return;
            }
            if (!reply && reply.error() == SourceError::NeedsAdmin)
                lock();
            answer(reply.transform([](const QVariantList &arguments) { return readArray<T>(arguments.value(0)); }));
        }, Window::Never);
    }
    // Whether the bus knows the helper: it is part of the package.
    [[nodiscard]] bool installed() const;
    // Makes polkit forget the password at once.
    void takePermissionBack();
    // Starts or stops the time until everything is locked again, and tells the window.
    void setUnlocked(bool unlocked);
    // Remembers that the password window is open.
    void setAsking(bool asking);

    QDBusConnection m_bus;
    QTimer m_autoLock;
    QTimer m_countdown;  // moves the shown time; runs only while unlocked
    std::chrono::seconds m_lockAfter{180};
    quint64 m_generation = 0;
    bool m_unlocked = false;
    bool m_asking = false;
};

}  // namespace argussweep::client
