#include "text_menu.h"

#include "desktop_menu.h"

#include <KLocalizedString>
#include <QClipboard>
#include <QGuiApplication>
#include <QIcon>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMouseEvent>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace argussweep::app {
namespace {

// Whether an item is a text field people can type in.
bool isText(const QQuickItem &item) { return item.inherits("QQuickTextInput") || item.inherits("QQuickTextEdit"); }

// The text field at a place of the window, inside whatever contains it.
QQuickItem *deepestText(QQuickItem &from, QPointF scenePosition)
{
    if (!from.isVisible() || !from.isEnabled())
        return nullptr;
    const bool inside = from.contains(from.mapFromScene(scenePosition));
    if (from.clip() && !inside)
        return nullptr;
    QList<QQuickItem *> children = from.childItems();
    std::ranges::stable_sort(children, {}, &QQuickItem::z);  // what is drawn last is on top
    for (auto child = children.crbegin(); child != children.crend(); ++child)
        if (QQuickItem *const found = deepestText(**child, scenePosition))
            return found;
    return inside && isText(from) ? &from : nullptr;
}

}  // namespace

TextMenu::TextMenu(QQuickWindow &window) : QObject(&window), m_window(window) { window.installEventFilter(this); }

QQuickItem *TextMenu::textAt(QPointF scenePosition) const { return deepestText(*m_window.contentItem(), scenePosition); }

bool TextMenu::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress) {
        const auto &press = *static_cast<QMouseEvent *>(event);
        if (press.button() == Qt::RightButton)
            if (QQuickItem *const text = textAt(press.scenePosition())) {
                open(*text, press.scenePosition());
                return true;
            }
    } else if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Menu) {
        if (QQuickItem *const text = m_window.activeFocusItem(); text != nullptr && isText(*text)) {
            open(*text, text->mapToScene(text->property("cursorRectangle").toRectF().bottomRight()));
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

void TextMenu::open(QQuickItem &text, QPointF scenePosition)
{
    text.forceActiveFocus(Qt::MouseFocusReason);
    auto *const menu = new QMenu;
    const bool editable = !text.property("readOnly").toBool();
    const bool selected = !text.property("selectedText").toString().isEmpty();
    const auto add = [&](const QString &title, const QString &icon, QKeySequence::StandardKey key, const char *method, bool possible) {
        // `text` is the receiver: if the field is gone when the menu is used, nothing happens.
        QAction *const action = menu->addAction(QIcon::fromTheme(icon), title, &text, [&text, method] { QMetaObject::invokeMethod(&text, method); });
        action->setShortcut(key);
        action->setEnabled(possible);
    };
    if (editable) {
        add(i18n("Undo"), u"edit-undo"_s, QKeySequence::Undo, "undo", text.property("canUndo").toBool());
        add(i18n("Redo"), u"edit-redo"_s, QKeySequence::Redo, "redo", text.property("canRedo").toBool());
        menu->addSeparator();
        add(i18n("Cut"), u"edit-cut"_s, QKeySequence::Cut, "cut", selected);
    }
    add(i18n("Copy"), u"edit-copy"_s, QKeySequence::Copy, "copy", selected);
    if (editable)
        add(i18n("Paste"), u"edit-paste"_s, QKeySequence::Paste, "paste", !QGuiApplication::clipboard()->text().isEmpty());
    menu->addSeparator();
    add(i18n("Select all"), u"edit-select-all"_s, QKeySequence::SelectAll, "selectAll", !text.property("text").toString().isEmpty());

    showMenu(menu, m_window, scenePosition);
}

}  // namespace argussweep::app
