// A real menu of the desktop, in a window of its own: the theme paints it and the desktop blurs what is behind it, as in
// every other KDE app. (The menus of Qt Quick Controls are painted inside the window, always solid.)
//     DesktopMenu { id: menu; MenuEntry { text: ...; onTriggered: ... } }      menu.open()
#pragma once
#include <QMenu>
#include <QPointer>
#include <QQmlListProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QVariant>
#include <qqmlintegration.h>

namespace argussweep::app {

// Shows `menu` at a place of `window`. It deletes itself when it closes.
void showMenu(QMenu *menu, QQuickWindow &window, QPointF scenePosition);

class MenuEntry : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString text MEMBER m_text NOTIFY changed)
    Q_PROPERTY(QString iconName MEMBER m_iconName NOTIFY changed)
    Q_PROPERTY(bool enabled MEMBER m_enabled NOTIFY changed)
    Q_PROPERTY(bool visible MEMBER m_visible NOTIFY changed)      // false: the menu opens without it
    Q_PROPERTY(bool checkable MEMBER m_checkable NOTIFY changed)
    Q_PROPERTY(bool checked MEMBER m_checked NOTIFY changed)      // only QML decides; a click does not change it
    Q_PROPERTY(bool separator MEMBER m_separator NOTIFY changed)  // a line, nothing else
public:
    using QObject::QObject;
    // Adds this entry to a menu that is about to open.
    void addTo(QMenu &menu);

Q_SIGNALS:
    void changed();
    // The entry was chosen.
    void triggered();

private:
    QString m_text, m_iconName;
    bool m_enabled = true, m_visible = true, m_checkable = false, m_checked = false, m_separator = false;
};

class DesktopMenu : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQmlListProperty<QObject> entries READ entries CONSTANT)  // MenuEntry, or DesktopMenu for a smaller menu
    Q_PROPERTY(QString title MEMBER m_title NOTIFY changed)              // of a smaller menu
    Q_PROPERTY(QString iconName MEMBER m_iconName NOTIFY changed)
    Q_PROPERTY(bool shown READ shown NOTIFY shownChanged)
    Q_CLASSINFO("DefaultProperty", "entries")
public:
    using QObject::QObject;
    ~DesktopMenu() override;

    [[nodiscard]] QQmlListProperty<QObject> entries() { return {this, &m_entries}; }
    [[nodiscard]] bool shown() const { return !m_menu.isNull(); }
    // At the pointer, or under `below`. The entries are read now, so they show how things are at this moment.
    Q_INVOKABLE void open(QQuickItem *below = nullptr);

Q_SIGNALS:
    void changed();
    void shownChanged();

private:
    // Adds the entries to a menu, smaller menus included.
    void fill(QMenu &menu);
    QList<QObject *> m_entries;
    QString m_title, m_iconName;
    QPointer<QMenu> m_menu;
};

}  // namespace argussweep::app
