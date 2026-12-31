// Names and icons of apps, from their menu entries.
#pragma once
#include <QHash>
#include <QString>

namespace argussweep::app {

inline const QString kKernelApp = QStringLiteral("kernel");  // key of the group "Linux kernel"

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
    // Asks the desktop's menu entries for an app nobody asked about before.
    [[nodiscard]] static AppName lookUp(const QString &app);
    QHash<QString, AppName> m_known;
};

// The login name of a user; the number when the computer does not know one.
[[nodiscard]] QString userName(quint32 id);

}  // namespace argussweep::app
