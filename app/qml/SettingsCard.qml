// A few settings that belong together.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Panel {
    property alias title: heading.text
    default property alias rows: list.data
    Layout.fillWidth: true
    Layout.maximumWidth: Sizes.unit * 44
    contentItem: ColumnLayout {
        id: list
        spacing: Kirigami.Units.largeSpacing * 1.5
        CardTitle { id: heading; visible: text !== "" }
    }
}
