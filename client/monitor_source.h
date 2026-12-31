// Where a window gets its readings from. The app only knows this interface; tests give it a source with fixed values.
#pragma once
#include "client/types.h"

#include <QObject>
#include <expected>
#include <functional>

namespace argussweep::client {

enum class SourceError { Gone, NeedsAdmin, Refused, Cancelled, Unavailable, Failed };
template <typename T>
using Answer = std::function<void(std::expected<T, SourceError>)>;

// Answers questions about one process. The service does it as the user, the administrator helper as root.
class ProcessAccess {
public:
    virtual ~ProcessAccess() = default;
    // The answer is dropped when `context` is deleted first.
    virtual void details(QObject *context, const ProcessKey &process, Answer<QList<Reading>> answer) = 0;
    // One of the long lists: "threads", "files", "connections", "environment" or "limits".
    virtual void list(QObject *context, const ProcessKey &process, const QString &list, Answer<TextTable> answer) = 0;
    // Does one of the actions of core/process/control.h.
    virtual void control(QObject *context, const ProcessKey &process, const QString &action, const QString &argument, Answer<bool> answer) = 0;
};

class MonitorSource : public QObject, public ProcessAccess {
    Q_OBJECT
public:
    enum class State { Connecting, Live, Unavailable };
    Q_ENUM(State)
    using QObject::QObject;

    // What to read from now on. No topics: nothing is read, and the service may end.
    virtual void want(const QStringList &topics, int intervalMs) = 0;
    // Whether there is a connection to the readings.
    [[nodiscard]] virtual State state() const = 0;
    // false: something that is wanted now has not been answered yet, so its absence says nothing.
    [[nodiscard]] virtual bool settled() const { return true; }
    // What every reading is called and means, by its id.
    [[nodiscard]] virtual const Catalogue &catalogue() const = 0;
    // The newest readings of the wanted topics.
    [[nodiscard]] virtual const QList<Device> &devices() const = 0;
    // The newest process list; empty when it is not wanted.
    [[nodiscard]] virtual const QList<Process> &processes() const = 0;

Q_SIGNALS:
    void stateChanged();
    void settledChanged();
    void catalogueChanged();
    void devicesChanged();
    void processesChanged();
};

}  // namespace argussweep::client
