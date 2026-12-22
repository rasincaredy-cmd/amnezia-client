import QtQuick
import QtQuick.Layouts
import Style 1.0
import "Controls2"
import "Controls2/TextTypes"

RowLayout {
    id: session
    required property var info
    spacing: 8

    Repeater {
        model: [qsTr("Загрузка"), qsTr("Отдача"), qsTr("В сети")]
        ColumnLayout {
            required property int index
            required property string modelData
            Layout.preferredWidth: 1
            Layout.fillWidth: true
            spacing: 2
            SmallTextType {
                Layout.fillWidth: true
                text: modelData
            }
            BodyTextType {
                Layout.fillWidth: true
                font.pixelSize: session.width < 410 ? 15 : 18
                font.weight: 600
                color: AmneziaStyle.color.textPrimary
                text: index === 0 ? session.info.down : index === 1 ? session.info.up
                      : session.info.duration
            }
            SmallTextType {
                Layout.fillWidth: true
                text: index === 0 ? session.info.received : index === 1 ? session.info.sent
                      : session.info.mode ? qsTr("%1 · %2 из %3").arg(session.info.transport.toUpperCase()).arg(session.info.streams).arg(session.info.workers)
                      : session.info.name || qsTr("AmneziaWG")
                textFormat: Text.PlainText
                elide: Text.ElideRight
                wrapMode: Text.NoWrap
            }
        }
    }
}
