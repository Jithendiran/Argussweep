#include "app_names.h"

#include <QFileInfo>
#include <QIcon>

using namespace Qt::StringLiterals;

namespace argussweep::app {
namespace {

// Icon themes draw these three as anything from a circuit board to a bell, so the app brings its own.
const QString kKernelGlyph = u"glyph:kernel"_s, kServicesGlyph = u"glyph:services"_s, kProgramGlyph = u"glyph:program"_s;
constexpr qsizetype kMaxCachedNames = 1024;

// The icon of a group: its own drawing, or a name in the icon theme or a file, as the menu entry says.
QString iconOf(const client::AppGroup &group)
{
    if (group.key == client::kKernelApp)
        return kKernelGlyph;
    if (group.key == client::kServicesApp)
        return kServicesGlyph;
    const QString &icon = group.menuIcon;
    return !icon.isEmpty() && (QFileInfo::exists(icon) || QIcon::hasThemeIcon(icon)) ? icon : kProgramGlyph;
}

}  // namespace

const AppName &AppNames::find(const QString &app, bool kernelThread)
{
    const client::AppGroup &group = m_groups.find(app, kernelThread);
    auto known = m_known.find(group.key);
    if (known == m_known.end()) {
        if (m_known.size() >= kMaxCachedNames)
            m_known.clear();
        known = m_known.insert(group.key, {group.key, group.name, iconOf(group), group.collection});
    }
    return *known;
}

}  // namespace argussweep::app
