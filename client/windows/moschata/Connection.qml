import QtQuick
import QtQuick.Layouts
import Style 1.0
import "Controls2"
import "Controls2/TextTypes"

Item {
    id: screen
    required property var info
    required property int inset
    signal navigate(int index)
    signal configureRelay()
    readonly property bool idle: info.state === "idle"
    readonly property bool online: info.state === "connected"
    readonly property bool syncing: info.state === "sync"
    readonly property bool recovering: info.state === "recovering"
    readonly property bool narrow: width < 510
    readonly property bool blocked: idle && !(info.mode ? info.relay : info.direct)
    readonly property bool offer: idle && info.offerRelay
    readonly property int excluded: info.siteCount + info.programCount
    readonly property bool stopping: info.state === "stopping"
    readonly property bool waiting: !stopping && !idle && !online && !syncing
    property int seconds: 0
    onWaitingChanged: seconds = 0
    onRecoveringChanged: seconds = 0

    Timer {
        interval: 1000
        repeat: true
        running: screen.waiting
        onTriggered: screen.seconds++
    }

    Item {
        id: scenery
        width: parent.width
        height: Math.min(342, Math.round(parent.height * 0.455))
        Landscape { anchors.fill: parent }
        Landscape {
            objectName: "onlineLandscape"
            anchors.fill: parent
            online: true
            opacity: screen.online ? 1 : 0
            Behavior on opacity {
                NumberAnimation { duration: 480; easing.type: Easing.InOutSine }
            }
        }
    }

    ColumnLayout {
        x: screen.inset
        width: Math.min(parent.width - 2*screen.inset, 320)
        anchors.verticalCenter: scenery.verticalCenter
        spacing: 6
        H2TextType {
            Layout.fillWidth: true
            font.pixelSize: screen.narrow ? 29 : 34
            font.weight: 650
            font.letterSpacing: -0.8
            lineHeight: 44
            text: screen.online ? qsTr("VPN включён")
                : screen.stopping ? qsTr("Отключение…")
                : screen.recovering ? qsTr("Восстановление")
                : screen.syncing || screen.idle ? qsTr("VPN выключен")
                : qsTr("Подключение…")
        }
        BodyTextType {
            Layout.preferredWidth: Math.min(290, parent.width)
            Layout.minimumHeight: 24
            textFormat: Text.PlainText
            maximumLineCount: 2
            elide: Text.ElideRight
            color: screen.online ? AmneziaStyle.color.signal : AmneziaStyle.color.textSecondary
            text: screen.online ? (screen.info.mode ? qsTr("Обход через VK Teams") : qsTr("Обычный VPN · AmneziaWG"))
                : screen.recovering ? qsTr("Попытка %1 из 5 · %2").arg(screen.info.retry).arg(screen.info.progress)
                : screen.syncing || screen.info.state === "preparing" ? qsTr("Обновляем подписку…")
                : !screen.idle ? screen.info.progress
                : screen.blocked ? qsTr("Режим недоступен по подписке")
                : screen.offer ? qsTr("Обычный VPN не отвечает")
                : qsTr("Соединение без VPN")
        }
        ButtonType {
            objectName: "connectButton"
            Layout.topMargin: 16
            Layout.preferredWidth: screen.offer ? 218 : 184
            enabled: !screen.syncing && !screen.stopping
            text: screen.stopping ? qsTr("Отключаем…")
                : screen.online ? qsTr("Отключить")
                : screen.blocked ? qsTr("К подписке")
                : screen.offer ? qsTr("Попробовать обход")
                : screen.idle || screen.syncing ? qsTr("Подключить") : qsTr("Отменить")
            variant: screen.online ? ButtonType.Secondary : ButtonType.Primary
            onClicked: {
                if (screen.blocked) screen.navigate(4)
                else Moschata.toggle(screen.offer ? 1 : screen.info.mode)
            }
        }
    }

    ColumnLayout {
        anchors.top: scenery.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: screen.inset
        anchors.rightMargin: screen.inset
        anchors.bottomMargin: 18
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            BodyTextType {
                Layout.fillWidth: true
                font.pixelSize: 18
                font.weight: 600
                text: qsTr("Режим подключения")
                color: AmneziaStyle.color.textPrimary
            }
            SmallTextType {
                objectName: "relaySettings"
                visible: screen.idle && screen.info.mode === 1 && !screen.blocked
                text: screen.narrow ? qsTr("Настроить") : qsTr("Настроить обход")
                color: AmneziaStyle.color.accentLight
                font.underline: hover.hovered
                Accessible.role: Accessible.Button
                Accessible.onPressAction: screen.configureRelay()
                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: screen.configureRelay() }
                activeFocusOnTab: true
                Keys.onReturnPressed: screen.configureRelay()
                Keys.onSpacePressed: screen.configureRelay()
            }
            SmallTextType {
                visible: screen.online && screen.excluded > 0
                text: qsTr("Без VPN · %1").arg(screen.excluded)
                font.pixelSize: 14
                color: AmneziaStyle.color.textTertiary
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: modes.implicitHeight + 8
            radius: 14
            color: AmneziaStyle.color.bgSurface
            ColumnLayout {
                id: modes
                anchors.fill: parent
                anchors.margins: 4
                spacing: 0
                Repeater {
                    model: [qsTr("Обычный VPN"), qsTr("Обход")]
                    RadioItemType {
                        required property int index
                        required property string modelData
                        objectName: "mode" + index
                        Layout.fillWidth: true
                        text: modelData
                        readonly property bool supported: index === 0 ? screen.info.direct : screen.info.relay
                        subtitle: !supported ? qsTr("Недоступен по подписке")
                                 : index === 0 ? qsTr("Напрямую через AmneziaWG")
                                 : screen.narrow ? qsTr("Через VK Teams") : qsTr("Через VK Teams, если обычный VPN не работает")
                        icon.source: index === 0 ? "qrc:/images/controls/globe-2.svg" : "qrc:/images/controls/split-tunneling.svg"
                        icon.color: checked ? AmneziaStyle.color.accentLight : AmneziaStyle.color.iconSecondary
                        separatorColor: AmneziaStyle.color.navigationBorder
                        showSeparator: index === 0
                        checked: screen.info.mode === index
                        enabled: screen.idle && supported
                        opacity: supported && (enabled || checked) ? 1 : 0.55
                        onClicked: Moschata.selectMode(index)
                        RadioIndicatorType {
                            checked: screen.info.mode === index
                            scale: 0.83
                        }
                    }
                }
            }
        }

        Item { Layout.fillHeight: true }
        SmallTextType {
            Layout.fillWidth: true
            visible: screen.info.message !== "" && screen.idle && !screen.offer
            text: screen.info.message
            color: AmneziaStyle.color.statusWarning
        }
        ColumnLayout {
            visible: screen.waiting
            Layout.fillWidth: true
            spacing: 4
            BodyTextType {
                Layout.fillWidth: true
                text: qsTr("Прошло %1 с").arg(screen.seconds)
            }
            SmallTextType {
                Layout.fillWidth: true
                text: screen.recovering ? qsTr("Пока связь восстанавливается, трафик может идти без VPN.")
                    : screen.info.mode === 0 ? qsTr("Ожидаем подключения. Можно отменить в любой момент.")
                    : screen.seconds < 8 ? qsTr("Подключение через VK Teams может занять больше минуты.")
                    : screen.seconds < 20 ? qsTr("Подождите немного. Соединение ещё устанавливается.")
                    : screen.seconds < 40 ? qsTr("Подключение продолжается. Если не получится, мы сообщим.")
                    : qsTr("Всё ещё ждём ответа. Можно подождать или отменить подключение.")
            }
        }
        Session {
            Layout.fillWidth: true
            visible: screen.online
            opacity: screen.online ? 1 : 0
            Behavior on opacity {
                NumberAnimation { duration: 320; easing.type: Easing.OutCubic }
            }
            info: screen.info
        }
        RowLayout {
            visible: screen.offer
            Layout.fillWidth: true
            SmallTextType {
                Layout.fillWidth: true
                text: screen.narrow ? qsTr("Повторить напрямую?") : qsTr("Можно повторить попытку с обычным VPN.")
            }
            ButtonType {
                text: qsTr("Повторить")
                variant: ButtonType.Tonal
                size: ButtonType.Medium
                onClicked: Moschata.toggle(0)
            }
        }
        ListItemType {
            Layout.fillWidth: true
            visible: (screen.idle || screen.syncing) && !screen.info.message
            text: screen.excluded ? qsTr("Без VPN · сайты %1, программы %2").arg(screen.info.siteCount).arg(screen.info.programCount) : qsTr("Исключения")
            subtitle: screen.excluded ? qsTr("Эти сервисы видят ваш обычный IP-адрес") : qsTr("Выбрать сайты и приложения")
            icon.source: "qrc:/images/controls/app.svg"
            icon.color: AmneziaStyle.color.iconSecondary
            trailingIconSource: "qrc:/images/controls/chevron-right.svg"
            showSeparator: false
            leftPadding: 2
            rightPadding: 0
            onClicked: screen.navigate(1)
        }
    }
}
