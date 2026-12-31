// The surface of every card. A step lighter than the window, from the desktop's own colours.
import QtQuick
import org.kde.kirigami as Kirigami

Rectangle {
    property bool raised: false   // the pointer is on something that can be clicked
    property bool chosen: false
    property bool focused: false

    radius: Kirigami.Units.cornerRadius * 2
    color: Tones.dark ? Kirigami.ColorUtils.tintWithAlpha(Tones.palette.window, Tones.palette.windowText, raised ? 0.085 : 0.045)
                      : raised ? Kirigami.ColorUtils.tintWithAlpha(Tones.palette.base, Tones.palette.windowText, 0.025) : Tones.palette.base
    border.width: focused || chosen ? 2 : 1
    border.color: focused ? Kirigami.Theme.focusColor : Qt.alpha(Tones.palette.windowText, chosen ? 0.45 : raised ? 0.18 : 0.09)
    Behavior on color { ColorAnimation { duration: Kirigami.Units.shortDuration } }
}
