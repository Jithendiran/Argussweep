// Every text of the app. Always only text: programs, drives and USB devices choose their own names, and Qt would show one
// with HTML in it as a small web page. And always in the desktop's font, also when that changes while the app is open.
import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami

Controls.Label {
    textFormat: Text.PlainText
    font.family: Kirigami.Theme.defaultFont.family
    font.pointSize: Kirigami.Theme.defaultFont.pointSize
}
