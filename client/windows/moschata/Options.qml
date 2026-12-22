import QtQuick
import QtQuick.Layouts
import Style 1.0
import "Controls2"
import "Controls2/TextTypes"

ColumnLayout {
    id: screen
    required property var info
    spacing: 24
    H2TextType {
        Layout.fillWidth: true
        text: qsTr("Настройки")
        font.weight: 620
        font.pixelSize: 28
        font.letterSpacing: -0.4
    }
    SwitchRowType {
        Layout.fillWidth: true
        visible: screen.info.trayAvailable
        text: qsTr("Сворачивать в трей")
        descriptionText: qsTr("При закрытии окна VPN продолжит работать. Для выхода нажмите правой кнопкой на значок в трее.")
        checked: screen.info.toTray
        onToggled: Moschata.setOption("toTray", checked)
    }
    SwitchRowType {
        Layout.fillWidth: true
        text: qsTr("Запускать вместе с Windows")
        descriptionText: qsTr("VPN останется выключенным до подключения вручную.")
        checked: screen.info.startup
        onToggled: Moschata.setOption("startup", checked)
    }
    SwitchRowType {
        Layout.fillWidth: true
        text: qsTr("Восстанавливать соединение")
        descriptionText: qsTr("До пяти попыток в выбранном режиме. Во время обрыва трафик может идти без VPN.")
        checked: screen.info.reconnect
        enabled: screen.info.state === "idle"
        onToggled: Moschata.setOption("reconnect", checked)
    }
    SmallTextType {
        Layout.fillWidth: true
        visible: screen.info.state !== "idle"
        text: qsTr("Отключите VPN, чтобы изменить восстановление связи.")
    }
    SmallTextType {
        Layout.fillWidth: true
        visible: text !== ""
        text: screen.info.optionError
        color: AmneziaStyle.color.statusWarning
    }
    Item { Layout.fillHeight: true }
    SmallTextType {
        text: qsTr("Moschata VPN для Windows · %1").arg(Qt.application.version)
    }
}
