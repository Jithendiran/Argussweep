#include "client/app_group.h"

#include <KLocalizedString>
#include <KService>
#include <pwd.h>
#include <vector>

using namespace Qt::StringLiterals;

namespace argussweep::client {
namespace {

constexpr qsizetype kMaxCachedNames = 1024;

// Some programs ship two menu entries, one of them hidden, and start processes under both names. The entry that stands
// for all of one program's entries: same name and same command, the shown one first.
KService::Ptr mainEntry(const KService::Ptr &entry)
{
    const auto better = [](const KService::Ptr &a, const KService::Ptr &b) {
        return a->noDisplay() != b->noDisplay() ? b->noDisplay() : a->desktopEntryName() < b->desktopEntryName();
    };
    KService::Ptr found = entry;
    for (const KService::Ptr &other : KService::allServices())
        if (other->isApplication() && other->name() == entry->name() && other->exec() == entry->exec() && better(other, found))
            found = other;
    return found;
}

}  // namespace

const AppGroup &AppGroups::find(const QString &app, bool kernelThread)
{
    const QString key = kernelThread ? kKernelApp : app.startsWith(u"unit:") ? u"unit:"_s : app;
    auto known = m_known.find(key);
    if (known == m_known.end()) {
        if (m_known.size() >= kMaxCachedNames)
            m_known.clear();
        known = m_known.insert(key, kernelThread ? AppGroup{key, i18n("Linux kernel"), {}, true} : lookUp(key));
    }
    return *known;
}

AppGroup AppGroups::lookUp(const QString &app)
{
    if (app.startsWith(u"unit:"))
        return {kServicesApp, i18n("Background services"), {}, true};
    if (app.isEmpty())
        return {u"other"_s, i18n("Other processes"), {}, true};
    KService::Ptr entry = KService::serviceByDesktopName(app);
    if (!entry)
        entry = KService::serviceByDesktopName(app.toLower());
    if (!entry)
        return {app, app, {}, false};
    const KService::Ptr main = mainEntry(entry);
    return {main == entry ? app : main->desktopEntryName(), main->name(), main->icon(), false};
}

QString userName(quint32 id)
{
    static QHash<quint32, QString> known;
    if (const auto found = known.constFind(id); found != known.cend())
        return *found;
    if (known.size() >= kMaxCachedNames)
        known.clear();
    std::vector<char> buffer(16 * 1024);
    passwd entry{}, *result = nullptr;
    const bool found = getpwuid_r(id, &entry, buffer.data(), buffer.size(), &result) == 0 && result != nullptr;
    return *known.insert(id, found ? QString::fromLocal8Bit(entry.pw_name) : QString::number(id));
}

}  // namespace argussweep::client
