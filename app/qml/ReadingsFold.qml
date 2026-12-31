// A group of readings of one device, to unfold. Not there when the device says nothing of them.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Panel {
    id: root
    property string title
    property string device
    property list<string> metrics
    property list<string> sections
    property bool open: true
    property bool explained: false   // with what each of them means

    Layout.fillWidth: true
    inset: Kirigami.Units.smallSpacing
    visible: readings.count > 0
    ReadingListModel {
        id: readings
        deviceId: root.device
        metrics: root.metrics
        // Neither metrics nor sections would mean: all of them.
        sections: root.sections.length + root.metrics.length > 0 ? root.sections : ["none"]
        onlyKnown: true
    }
    contentItem: Fold {
        title: root.title
        open: root.open
        ColumnLayout {
            spacing: 0
            Repeater {
                model: readings
                ReadingRow { Layout.fillWidth: true; quiet: true; expanded: root.explained }
            }
        }
    }
}
