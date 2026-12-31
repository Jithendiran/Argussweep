// The right-click menu of every text field: the desktop's own kind of menu, like the other menus of the app.
// KDE's text fields bring one that is painted inside the window, where the desktop cannot make it glass.
#pragma once
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>

namespace argussweep::app {

class TextMenu : public QObject {
    Q_OBJECT
public:
    explicit TextMenu(QQuickWindow &window);
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    // The text field at a place of the window; nullptr when there is none.
    [[nodiscard]] QQuickItem *textAt(QPointF scenePosition) const;
    // Shows undo, cut, copy, paste and the rest for this text field.
    void open(QQuickItem &text, QPointF scenePosition);
    QQuickWindow &m_window;  // the parent, so it lives longer
};

}  // namespace argussweep::app
