#include "process_actions.h"

#include <KLocalizedString>
#include <QTimer>
#include <algorithm>
#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace argussweep::app {
namespace {

constexpr auto kTimeToQuit = 5s;

// The sentence that says an action has worked.
QString doneText(const QString &action, const QString &name)
{
    if (action == u"quit")
        return i18n("Asked %1 to quit", name);
    if (action == u"force-quit")
        return i18n("Ended %1", name);
    if (action == u"pause")
        return i18n("Paused %1", name);
    if (action == u"resume")
        return i18n("%1 continues", name);
    return i18n("Changed %1", name);
}

}  // namespace

struct ProcessActions::Job {
    QString name, action, argument;
    QVariantList keys;
    int waiting = 0, done = 0;
    client::SourceError worst = client::SourceError::Gone;
    QList<client::ProcessKey> refused;  // need the administrator
};

client::ProcessKey keyFrom(const QVariantMap &map)
{
    return {map.value(u"pid"_s).toUInt(), map.value(u"start"_s).toString().toULongLong()};
}

ProcessActions::ProcessActions(client::MonitorSource &user, client::ProcessAccess &admin, QObject *parent)
    : QObject(parent), m_user(user), m_admin(admin)
{
}

void ProcessActions::run(const QString &name, const QVariantList &keys, const QString &action, const QString &argument)
{
    if (keys.isEmpty())
        return;
    const QVariantList asked = action == u"quit" ? mainProcesses(keys) : keys;
    auto job = std::make_shared<Job>(Job{name, action, argument, keys, int(asked.size()), 0, client::SourceError::Gone, {}});
    for (const QVariant &key : asked)
        runOne(job, keyFrom(key.toMap()), m_user);
}

QVariantList ProcessActions::mainProcesses(const QVariantList &keys) const
{
    QSet<quint32> chosen;
    for (const QVariant &key : keys)
        chosen.insert(keyFrom(key.toMap()).pid);
    QHash<client::ProcessKey, quint32> parents;
    for (const client::Process &process : m_user.processes())
        if (chosen.contains(process.key.pid))
            parents.insert(process.key, process.parent);
    QVariantList out;
    for (const QVariant &key : keys)
        if (!chosen.contains(parents.value(keyFrom(key.toMap()))))
            out.append(key);
    return out.isEmpty() ? keys : out;
}

void ProcessActions::runOne(const std::shared_ptr<Job> &job, const client::ProcessKey &key, client::ProcessAccess &access)
{
    const bool asAdmin = &access == &m_admin;
    access.control(this, key, job->action, job->argument, [this, job, key, asAdmin](const auto &answer) {
        if (answer)
            ++job->done;
        else if (answer.error() == client::SourceError::NeedsAdmin && !asAdmin)
            job->refused.append(key);
        else if (answer.error() != client::SourceError::Gone)
            job->worst = answer.error();
        --job->waiting;
        if (asAdmin && !answer && (answer.error() == client::SourceError::Cancelled || answer.error() == client::SourceError::NeedsAdmin))
            job->refused.clear();  // the person said no: do not ask again for every other process
        if (job->waiting > 0)
            return;
        if (job->refused.isEmpty())
            return finished(*job);
        // One after the other, so that there is one password window and not one for each process.
        ++job->waiting;
        runOne(job, job->refused.takeFirst(), m_admin);
    });
}

void ProcessActions::finished(const Job &job)
{
    if (job.done > 0) {
        Q_EMIT message(doneText(job.action, job.name));
        if (job.action == u"quit")
            QTimer::singleShot(kTimeToQuit, this, [this, name = job.name, keys = job.keys] { checkGone(name, keys); });
        return;
    }
    switch (job.worst) {
    case client::SourceError::Gone: Q_EMIT message(i18n("%1 had already ended", job.name)); break;
    case client::SourceError::Cancelled: break;  // the person closed the password window and knows it
    case client::SourceError::Refused: Q_EMIT message(i18n("%1 is part of Linux and cannot be changed", job.name)); break;
    case client::SourceError::NeedsAdmin: Q_EMIT message(i18n("%1 was not changed: administrator access was not given", job.name)); break;
    case client::SourceError::Unavailable: Q_EMIT message(i18n("%1 belongs to another user, and the administrator helper is not installed", job.name)); break;
    case client::SourceError::Failed: Q_EMIT message(i18n("%1 could not be changed", job.name)); break;
    }
}

void ProcessActions::checkGone(const QString &name, const QVariantList &keys)
{
    QVariantList left;
    for (const QVariant &key : keys) {
        const client::ProcessKey wanted = keyFrom(key.toMap());
        if (std::ranges::any_of(m_user.processes(), [&](const client::Process &p) { return p.key == wanted; }))
            left.append(key);
    }
    if (!left.isEmpty())
        Q_EMIT stillRunning(name, left);
}

}  // namespace argussweep::app
