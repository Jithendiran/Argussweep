// Names and icons of apps, from their menu entries.
#pragma once
#include "client/app_group.h"

#include <QHash>
#include <QString>

namespace argussweep::app {

using client::kKernelApp;
using client::userName;

struct AppName {
    QString key;   // processes with the same key are shown together
    QString name;
    QString icon;  // of the icon theme, or "glyph:NAME": one of the app's own icons, which look right in every theme
    bool collection = false;  // unrelated processes shown together: actions on all of them at once make no sense
};

class AppNames {
public:
    // `app` as reported by the service: an app id, "unit:NAME.service", or empty.
    [[nodiscard]] const AppName &find(const QString &app, bool kernelThread);

private:
    client::AppGroups m_groups;
    QHash<QString, AppName> m_known;  // by key: looking up an icon reads the theme
};

}  // namespace argussweep::app
