// Quiet text beside something more important.
import QtQuick
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

PlainLabel {
    font: Kirigami.Theme.smallFont
    color: Kirigami.Theme.disabledTextColor
    elide: Text.ElideRight
}
