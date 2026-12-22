import QtQuick
import QtQuick.Layouts
import Style 1.0
import "Controls2"
import "Controls2/TextTypes"

Item {
    id: screen
    required property var info
    required property int inset
    property bool editing: false
    property bool deleting: false
    property bool importing: false
    readonly property bool idle: info.state === "idle"
    readonly property bool sync: info.state === "sync"
    readonly property bool entry: !info.saved || editing
    signal home()

    function reset() {
        editing = false
        deleting = false
        importing = false
        link.passwordRevealed = false
        link.textField.clear()
    }

    Landscape {
        width: parent.width
        height: Math.min(256, parent.height * 0.39)
        visible: !screen.info.saved
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: screen.inset
        spacing: 16
        Item {
            visible: !screen.info.saved
            Layout.preferredHeight: 18
        }
        H2TextType {
            Layout.fillWidth: true
            font.pixelSize: screen.width < 500 ? 23 : 30
            font.letterSpacing: -0.5
            font.weight: 620
            text: !screen.info.saved ? qsTr("Добро пожаловать")
                : screen.editing ? qsTr("Замена подписки") : qsTr("Подписка")
        }
        BodyTextType {
            visible: !screen.info.saved
            Layout.preferredWidth: 250
            text: qsTr("Добавьте подписку для этого компьютера.")
        }
        Item {
            visible: !screen.info.saved
            Layout.preferredHeight: 60
        }
        BodyTextType {
            visible: screen.entry
            Layout.fillWidth: true
            text: qsTr("В боте выберите этот ПК и скопируйте персональную ссылку подписки.")
        }
        TextFieldType {
            id: link
            objectName: "subscriptionInput"
            Layout.fillWidth: true
            visible: screen.entry
            enabled: screen.idle
            passwordToggle: textField.text !== ""
            placeholderText: screen.editing ? qsTr("Новая ссылка") : qsTr("Ссылка подписки")
            buttonText: textField.text === "" ? qsTr("Вставить") : ""
            clickedFunc: function() { textField.paste() }
            textField.onAccepted: if (add.enabled) add.clicked()
        }

        RowLayout {
            Layout.fillWidth: true
            visible: screen.entry
            spacing: 10
            ButtonType {
                id: add
                objectName: "importButton"
                Layout.fillWidth: true
                text: screen.sync ? qsTr("Проверяем…") : screen.editing ? qsTr("Заменить") : qsTr("Добавить подписку")
                enabled: screen.idle && link.textField.text.trim() !== ""
                loading: screen.sync
                onClicked: {
                    screen.importing = true
                    Moschata.refresh(link.textField.text)
                }
            }
            ButtonType {
                visible: screen.editing
                enabled: screen.idle
                text: qsTr("Отмена")
                variant: ButtonType.Tonal
                onClicked: screen.reset()
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: !screen.entry
            spacing: 6
            BodyTextType {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                font.pixelSize: 20
                font.weight: 600
                text: screen.info.label || qsTr("Этот компьютер")
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
            }
            BodyTextType {
                Layout.fillWidth: true
                maximumLineCount: 2
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: screen.info.description
                color: screen.info.active ? AmneziaStyle.color.signal : AmneziaStyle.color.statusWarning
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 8
                SmallTextType {
                    Layout.fillWidth: true
                    text: qsTr("Обновлено %1").arg(screen.info.updated)
                }
                ButtonType {
                    objectName: "refreshButton"
                    enabled: screen.idle
                    variant: ButtonType.Tonal
                    size: ButtonType.Medium
                    text: screen.sync ? qsTr("Обновляем…") : qsTr("Обновить")
                    loading: screen.sync
                    leftImageSource: screen.sync ? "" : "qrc:/images/controls/refresh-cw.svg"
                    onClicked: Moschata.refresh()
                }
            }
            SmallTextType {
                visible: !screen.idle && !screen.sync
                Layout.fillWidth: true
                text: qsTr("Чтобы изменить подписку, отключите VPN.")
            }
        }

        SmallTextType {
            Layout.fillWidth: true
            visible: text !== ""
            text: screen.info.message
            color: AmneziaStyle.color.statusWarning
        }
        ButtonType {
            Layout.fillWidth: true
            text: !screen.info.saved ? qsTr("Открыть бота в Telegram") : qsTr("Управление и продление в боте")
            leftImageSource: "qrc:/images/controls/telegram.svg"
            variant: ButtonType.Secondary
            onClicked: Qt.openUrlExternally("https://t.me/MoschataVPN_bot")
        }
        Item { Layout.fillHeight: true }
        SmallTextType {
            Layout.fillWidth: true
            visible: screen.deleting
            text: qsTr("Удалить подписку с этого компьютера? Оплаченный срок сохранится.")
        }
        RowLayout {
            visible: !screen.entry
            enabled: screen.idle
            Layout.fillWidth: true
            ButtonType {
                Layout.fillWidth: true
                variant: ButtonType.Tonal
                objectName: "replaceButton"
                text: screen.deleting ? qsTr("Отмена") : qsTr("Заменить ссылку")
                onClicked: {
                    if (screen.deleting) screen.deleting = false
                    else {
                        Moschata.discardMessage()
                        screen.editing = true
                        link.textField.forceActiveFocus()
                    }
                }
            }
            ButtonType {
                Layout.fillWidth: true
                variant: ButtonType.Destructive
                objectName: "removeButton"
                text: screen.deleting ? qsTr("Да, удалить") : qsTr("Удалить")
                onClicked: {
                    if (screen.deleting) {
                        Moschata.forget()
                        screen.reset()
                        if (!Moschata.view.saved) screen.home()
                    } else screen.deleting = true
                }
            }
        }
    }
}
