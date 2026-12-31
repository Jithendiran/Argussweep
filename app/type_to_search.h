// Typing anywhere on a page goes to its search field, without clicking it first.
#pragma once
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <qqmlintegration.h>

namespace argussweep::app {

class TypeToSearch : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickItem *field MEMBER m_field WRITE setField NOTIFY changed)
    Q_PROPERTY(bool enabled MEMBER m_enabled NOTIFY changed)  // off while a menu or dialog is open
public:
    using QObject::QObject;
    void setField(QQuickItem *field);
    bool eventFilter(QObject *watched, QEvent *event) override;

Q_SIGNALS:
    void changed();

private:
    // Listens to the keys of the window the field is in.
    void watch(QQuickWindow *window);
    QPointer<QQuickItem> m_field;
    QPointer<QQuickWindow> m_window;
    bool m_enabled = true;
};

}  // namespace argussweep::app
