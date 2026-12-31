// The groups of an inspector, below each other, in a view that scrolls.
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Controls.ScrollView {
    id: root
    default property alias content: column.data
    Layout.fillWidth: true
    Layout.fillHeight: true
    contentWidth: availableWidth
    Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
    ColumnLayout {
        id: column
        x: Sizes.unit * 0.75
        width: root.availableWidth - 2 * x
        spacing: Kirigami.Units.largeSpacing
    }
}
