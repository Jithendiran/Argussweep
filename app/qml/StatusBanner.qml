// Says why nothing moves. At the top of every page.
import QtQuick
import org.kde.kirigami as Kirigami
import io.github.jithendiran.Argussweep

Kirigami.InlineMessage {
    position: Kirigami.InlineMessage.Position.Header
    visible: Session.state === Session.Unavailable
    type: Kirigami.MessageType.Warning
    text: i18n("The monitor service does not answer. Trying again…")
}
