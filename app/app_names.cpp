#include "app_names.h"

#include <KLocalizedString>
#include <KService>
#include <QFileInfo>
#include <QIcon>
#include <pwd.h>
#include <vector>

using namespace Qt::StringLiterals;

namespace argussweep::app {
namespace {

// Icon themes draw these three as anything from a circuit board to a bell, so the app brings its own.
const QString kKernelGlyph = u"glyph:kernel"_s, kServicesGlyph = u"glyph:services"_s, kProgramGlyph = u"glyph:program"_s;
constexpr qsizetype kMaxCachedNames = 1024;

// The icon of a menu entry: a name in the icon theme, or a file.
QString iconOf(const KService &entry)
{
    const QString icon = entry.icon();
    return QFileInfo::exists(icon) || QIcon::hasThemeIcon(icon) ? icon : kProgramGlyph;
}

}  // namespace

const AppName &AppNames::find(const QString &app, bool kernelThread)
{
    const QString key = kernelThread ? kKernelApp : app.startsWith(u"unit:") ? u"unit:"_s : app;
    auto known = m_known.find(key);
    if (known == m_known.end()) {
        if (m_known.size() >= kMaxCachedNames)
            m_known.clear();
        known = m_known.insert(key, kernelThread ? AppName{key, i18n("Linux kernel"), kKernelGlyph, true} : lookUp(key));
    }
    return *known;
}

AppName AppNames::lookUp(const QString &app)
{
    if (app.startsWith(u"unit:"))
        return {u"services"_s, i18n("Background services"), kServicesGlyph, true};
    if (app.isEmpty())
        return {u"other"_s, i18n("Other processes"), kProgramGlyph, true};
    KService::Ptr entry = KService::serviceByDesktopName(app);
    if (!entry)
        entry = KService::serviceByDesktopName(app.toLower());
    if (entry)
        return {app, entry->name(), iconOf(*entry), false};
    return {app, app, kProgramGlyph, false};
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

}  // namespace argussweep::app
