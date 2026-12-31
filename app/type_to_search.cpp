#include "type_to_search.h"

#include <QKeyEvent>

namespace argussweep::app {
namespace {

// Something one can type: letters, numbers, signs. Not a space, which presses the button that has the focus, and no shortcut.
bool isText(const QKeyEvent &key)
{
    const QString text = key.text();
    return !text.isEmpty() && text.front().isPrint() && !text.front().isSpace() && !(key.modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
}

}  // namespace

void TypeToSearch::setField(QQuickItem *field)
{
    if (field == m_field)
        return;
    if (m_field != nullptr)
        disconnect(m_field, nullptr, this, nullptr);
    m_field = field;
    if (field != nullptr)
        connect(field, &QQuickItem::windowChanged, this, &TypeToSearch::watch);
    watch(field != nullptr ? field->window() : nullptr);
    Q_EMIT changed();
}

void TypeToSearch::watch(QQuickWindow *window)
{
    if (m_window != nullptr)
        m_window->removeEventFilter(this);
    m_window = window;
    if (window != nullptr)
        window->installEventFilter(this);
}

// Only moves the focus. The window then gives the key to the field, like any other key: nothing is typed by this class.
bool TypeToSearch::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress && m_enabled && m_field != nullptr && m_field->isVisible() && isText(*static_cast<QKeyEvent *>(event))) {
        const QQuickItem *focus = m_window->activeFocusItem();
        const bool typing = focus != nullptr && focus->flags().testFlag(QQuickItem::ItemAcceptsInputMethod);
        if (!typing)
            m_field->forceActiveFocus(Qt::ShortcutFocusReason);
    }
    return QObject::eventFilter(watched, event);
}

}  // namespace argussweep::app
