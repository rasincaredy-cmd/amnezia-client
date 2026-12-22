import QtQuick.Controls.impl
import QtQuick.Controls
import QtQuick
import QtQuick.Layouts
import Style 1.0
import "Controls2"
import "Controls2/TextTypes"

ButtonType {
    id: root
    property bool compact: false
    property bool active: false
    property string detail
    property string symbol
    property color tone: active || hovered ? AmneziaStyle.color.textPrimary : AmneziaStyle.color.navigationText
    Layout.fillWidth: true
    Layout.preferredHeight: detail && !compact ? 64 : 44
    horizontalPadding: 0
    verticalPadding: 0
    Accessible.name: text
    ToolTip.visible: compact && hovered
    ToolTip.text: text
    ToolTip.delay: 250
    background: Rectangle {
        radius: 10
        color: root.down ? AmneziaStyle.color.bgPanel : root.active ? AmneziaStyle.color.navigationActive
                       : root.hovered ? AmneziaStyle.color.bgSurfaceAlt : AmneziaStyle.color.transparent
        FocusRingType {
            visible: root.visualFocus
            radius: 10
        }
    }
    contentItem: RowLayout {
        spacing: 12
        IconImage {
            Layout.leftMargin: root.compact ? 0 : 14
            Layout.alignment: Qt.AlignCenter
            source: "qrc:/images/controls/" + root.symbol + ".svg"
            sourceSize: Qt.size(20,20)
            color: root.tone
        }
        ColumnLayout {
            visible: !root.compact
            Layout.fillWidth: true
            Layout.rightMargin: 8
            spacing: 1
            BodyTextType {
                Layout.fillWidth: true
                text: root.text
                font.pixelSize: 15
                font.weight: root.active || root.detail ? 600 : 500
                textFormat: Text.PlainText
                elide: Text.ElideRight
                wrapMode: Text.NoWrap
                color: root.tone
            }
            SmallTextType {
                Layout.fillWidth: true
                visible: root.detail !== ""
                maximumLineCount: 2
                text: root.detail
                textFormat: Text.PlainText
                elide: Text.ElideRight
                wrapMode: Text.WordWrap
                font.pixelSize: 13
            }
        }
    }
}
