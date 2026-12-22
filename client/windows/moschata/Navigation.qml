import QtQuick
import QtQuick.Layouts
import Style 1.0
import "Controls2"
import "Controls2/TextTypes"

Rectangle {
    id: rail
    required property int page
    required property var info
    readonly property bool compact: width < 100
    signal navigate(int index)
    color: AmneziaStyle.color.bgSurface

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: rail.compact ? 10 : 12
        anchors.topMargin: 26
        anchors.bottomMargin: 18
        spacing: 5
        RowLayout {
            Layout.fillWidth: true
            Layout.bottomMargin: 24
            spacing: 8
            Image {
                Layout.preferredWidth: 40
                Layout.preferredHeight: 40
                Layout.leftMargin: rail.compact ? 0 : 8
                Layout.alignment: Qt.AlignCenter
                source: "moschata.png"
                mipmap: true
            }
            H2TextType {
                Layout.fillWidth: true
                visible: !rail.compact
                text: qsTr("Moschata")
                font.pixelSize: 22
                font.letterSpacing: -0.5
                font.weight: 700
            }
        }
        Repeater {
            model: [qsTr("Подключение"), qsTr("Исключения"), qsTr("Подписка"), qsTr("Настройки"), qsTr("Помощь")]
            NavItem {
                required property int index
                required property string modelData
                readonly property int destination: [0,1,4,2,3][index]
                objectName: "nav" + destination
                visible: destination !== 4 || rail.info.saved
                text: modelData
                symbol: ["globe-2","app","file-check-2","settings","help-circle"][index]
                compact: rail.compact
                active: rail.page === destination
                onClicked: rail.navigate(destination)
            }
        }
        Item { Layout.fillHeight: true }
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            visible: !rail.compact && rail.info.saved
            height: 1
            color: AmneziaStyle.color.borderFaint
        }
        NavItem {
            objectName: "subscriptionNav"
            readonly property bool connected: rail.info.state === "connected" && rail.page !== 0
            visible: !rail.compact && rail.info.saved
            symbol: connected ? "radio" : "monitor"
            text: connected ? (rail.info.mode ? qsTr("VK Teams") : qsTr("AmneziaWG")) : rail.info.label || qsTr("Этот компьютер")
            detail: connected ? qsTr("В сети · %1").arg(rail.info.duration) : rail.info.description.replace(/^Действует до /, qsTr("До "))
            compact: rail.compact
            active: false
            tone: AmneziaStyle.color.textSecondary
            onClicked: rail.navigate(connected ? 0 : 4)
        }
    }
}
