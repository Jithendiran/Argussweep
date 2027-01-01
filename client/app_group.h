// Which app a process is shown under, and the name of that app: the rule the window and the terminal share.
#pragma once
#include <QHash>
#include <QString>

namespace argussweep::client {

inline const QString kKernelApp = QStringLiteral("kernel");      // key of the group "Linux kernel"
inline const QString kServicesApp = QStringLiteral("services");  // key of the group "Background services"

struct AppGroup {
    QString key;   // processes with the same key are shown together
    QString name;
    QString menuIcon;         // as the app's menu entry names it; empty when it has none
    bool collection = false;  // unrelated processes shown together: actions on all of them at once make no sense
};

class AppGroups {
public:
    // `app` as reported by the service: an app id, "unit:NAME.service", or empty. The answer is good until the next call.
    [[nodiscard]] const AppGroup &find(const QString &app, bool kernelThread);

private:
    // Asks the desktop's menu entries for an app nobody asked about before.
    [[nodiscard]] static AppGroup lookUp(const QString &app);
    QHash<QString, AppGroup> m_known;
};

// The login name of a user; the number when the computer does not know one.
[[nodiscard]] QString userName(quint32 id);

}  // namespace argussweep::client
