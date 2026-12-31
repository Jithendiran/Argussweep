#include "desktop_menu.h"

#include <QCursor>
#include <QIcon>
#include <utility>

namespace argussweep::app {

void showMenu(QMenu *menu, QQuickWindow &window, QPointF scenePosition)
{
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->winId();  // makes its window now: Wayland places a menu only beside the window it belongs to
    menu->windowHandle()->setTransientParent(&window);
    menu->popup(window.mapToGlobal(scenePosition.toPoint()));
}

void MenuEntry::addTo(QMenu &menu)
{
    if (!m_visible)
        return;
    if (m_separator) {
        menu.addSeparator();
        return;
    }
    // `this` is the receiver: when the page is gone, a late click does nothing.
    QAction *const action = menu.addAction(QIcon::fromTheme(m_iconName), m_text, this, &MenuEntry::triggered);
    action->setEnabled(m_enabled);
    action->setCheckable(m_checkable);
    action->setChecked(m_checked);
}

DesktopMenu::~DesktopMenu()
{
    if (m_menu != nullptr) {
        m_menu->disconnect(this);
        m_menu->close();
    }
}

void DesktopMenu::fill(QMenu &menu)
{
    for (QObject *const item : std::as_const(m_entries)) {
        if (auto *const entry = qobject_cast<MenuEntry *>(item)) {
            entry->addTo(menu);
        } else if (auto *const smaller = qobject_cast<DesktopMenu *>(item)) {
            smaller->fill(*menu.addMenu(QIcon::fromTheme(smaller->m_iconName), smaller->m_title));
        }
    }
}

void DesktopMenu::open(QQuickItem *below)
{
    const auto *const place = qobject_cast<QQuickItem *>(parent());
    QQuickWindow *const window = place == nullptr ? nullptr : place->window();
    if (window == nullptr || m_menu != nullptr)
        return;
    m_menu = new QMenu;
    fill(*m_menu);
    connect(m_menu, &QMenu::aboutToHide, this, [this] {
        m_menu = nullptr;
        Q_EMIT shownChanged();
    });
    showMenu(m_menu, *window, below != nullptr ? below->mapToScene({0, below->height()}) : QPointF(window->mapFromGlobal(QCursor::pos())));
    Q_EMIT shownChanged();
}

}  // namespace argussweep::app
