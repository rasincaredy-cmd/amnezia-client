import QtQuick
import QtQuick.Layouts
import Style 1.0
import "Controls2"
import "Controls2/TextTypes"

ColumnLayout {
    id: screen
    required property var info
    readonly property bool idle: info.state === "idle"
    property alias tab: tabs.currentIndex
    spacing: width < 410 ? 14 : 20

    H2TextType {
        Layout.fillWidth: true
        text: qsTr("Настройки")
        font.weight: 620
        font.pixelSize: 28
        font.letterSpacing: -0.4
    }
    SegmentedControlType {
        id: tabs
        objectName: "settingsTabs"
        Layout.fillWidth: true
        size: screen.width < 410 ? SegmentType.Small : SegmentType.Medium
        fill: true
        model: [qsTr("Общие"), qsTr("Обход"), qsTr("Обновления")]
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: tabs.currentIndex === 0
        spacing: screen.spacing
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
            descriptionText: qsTr("До пяти попыток. Во время обрыва трафик может идти без VPN.")
            checked: screen.info.reconnect
            enabled: screen.idle
            onToggled: Moschata.setOption("reconnect", checked)
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: tabs.currentIndex === 1
        spacing: 10
        BodyTextType {
            Layout.fillWidth: true
            text: qsTr("Потоки VK Teams")
            font.weight: 600
        }
        SegmentedControlType {
            objectName: "workerChoices"
            Layout.fillWidth: true
            enabled: screen.idle
            model: ["9","18","27","36"]
            fill: true
            size: SegmentType.Medium
            currentIndex: screen.info.workers / 9 - 1
            onActivated: index => Moschata.setRelay((index + 1) * 9, screen.info.transport)
        }
        SmallTextType {
            Layout.fillWidth: true
            text: qsTr("Начните с 18. Если скорость низкая, попробуйте 27 или 36. Больше потоков увеличивают нагрузку и не всегда ускоряют связь.")
        }
        BodyTextType {
            Layout.topMargin: 8
            Layout.fillWidth: true
            text: qsTr("Передача данных")
            font.weight: 600
        }
        SegmentedControlType {
            objectName: "transportChoices"
            Layout.fillWidth: true
            enabled: screen.idle
            model: ["TCP", "UDP"]
            fill: true
            size: SegmentType.Medium
            currentIndex: screen.info.transport === "tcp" ? 0 : 1
            onActivated: index => Moschata.setRelay(screen.info.workers, index ? "udp" : "tcp")
        }
        SmallTextType {
            Layout.fillWidth: true
            text: qsTr("TCP подходит для большинства сетей. UDP может снизить задержку. Если обход не подключается, вернитесь к TCP.")
        }
    }
    ColumnLayout {
        visible: tabs.currentIndex === 2
        Layout.fillWidth: true
        spacing: 16
        SwitchRowType {
            Layout.fillWidth: true
            text: qsTr("Обновлять автоматически")
            descriptionText: qsTr("Скачиваем обновления с GitHub и проверяем подпись. При полном выходе с выключенным VPN запустится установщик. Windows попросит подтверждение.")
            checked: screen.info.autoUpdate
            onToggled: Moschata.setOption("autoUpdate", checked)
        }
        SmallTextType {
            Layout.fillWidth: true
            visible: text !== ""
            text: screen.info.updateText
        }
        ButtonType {
            objectName: "updateButton"
            text: screen.info.updateReady ? qsTr("Установить") : qsTr("Проверить обновления")
            variant: ButtonType.Tonal
            enabled: !screen.info.updating && (!screen.info.updateReady || screen.idle)
            onClicked: screen.info.updateReady ? Moschata.installUpdate() : Moschata.checkUpdates()
        }
    }
    SmallTextType {
        Layout.fillWidth: true
        visible: !screen.idle && (tabs.currentIndex !== 2 || screen.info.updateReady)
        text: tabs.currentIndex === 2 ? qsTr("Для установки отключите VPN.") : qsTr("Отключите VPN, чтобы изменить параметры подключения.")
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
