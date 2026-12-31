// A card that only holds something.
import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami

Controls.Control {
    // The style sets each side by itself, so "padding" alone has no effect.
    property real inset: Kirigami.Units.largeSpacing * 2
    leftPadding: inset
    rightPadding: inset
    topPadding: inset
    bottomPadding: inset
    background: PanelBackground {}
}
