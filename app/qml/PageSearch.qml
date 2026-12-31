// The search field of a page. Typing anywhere on the page goes to it, Escape empties it.
import QtQuick
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Kirigami.SearchField {
    id: root

    property Item results       // the list below: gets the focus back
    property bool busy          // a menu or dialog is open: typing is for that
    property string shown       // what the list is searched for now
    signal edited(string words)

    text: shown
    onTextChanged: if (text !== shown) edited(text)
    onShownChanged: if (text !== shown) text = shown
    Keys.onEscapePressed: {
        clear();
        results.forceActiveFocus();
    }
    TypeToSearch {
        field: root
        enabled: !root.busy
    }
}
