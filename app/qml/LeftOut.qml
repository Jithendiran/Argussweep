// Below a table: programs of other users are missing in it, because Linux tells only the administrator about them.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

SmallLabel {
    property int count: 0
    Layout.fillWidth: true
    wrapMode: Text.Wrap
    text: Session.admin.unlocked ? i18n("Programs of other users are included.")
          : count === 0 ? "" : i18np("%1 program of other users is left out: Linux shows this only to the administrator.",
                                     "%1 programs of other users are left out: Linux shows this only to the administrator.", count)
}
