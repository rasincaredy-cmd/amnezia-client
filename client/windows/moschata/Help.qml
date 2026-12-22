import QtQuick
import QtQuick.Layouts
import Style 1.0
import "Controls2"
import "Controls2/TextTypes"

ColumnLayout {
    id: screen
    required property var info
    spacing: 14
    H2TextType {
        Layout.fillWidth: true
        text: qsTr("Помощь")
        font.weight: 620
        font.pixelSize: 28
    }
    BodyTextType {
        Layout.fillWidth: true
        font.weight: 600
        text: qsTr("Не получается подключиться?")
    }
    SmallTextType {
        Layout.fillWidth: true
        text: qsTr("Проверьте интернет и обновите подписку. Если обычный VPN не отвечает, выберите «Обход». Через VK Teams подключение может занять больше минуты.")
    }
    BodyTextType {
        Layout.fillWidth: true
        Layout.topMargin: 6
        font.weight: 600
        text: qsTr("Диагностика")
    }
    SmallTextType {
        Layout.fillWidth: true
        text: screen.info.lastFailure ? qsTr("Последний сбой · %1").arg(screen.info.lastFailure)
             : qsTr("С момента запуска сбоев не зафиксировано.")
        color: screen.info.lastFailure ? AmneziaStyle.color.statusWarning : AmneziaStyle.color.textTertiary
    }
    SmallTextType {
        Layout.fillWidth: true
        text: qsTr("В отчёте есть версии клиента и Windows, режим, статус, число исключений и последний сбой. Ссылок, ключей и IP-адресов нет.")
    }
    ButtonType {
        Layout.fillWidth: true
        objectName: "reportButton"
        variant: ButtonType.Tonal
        leftImageSource: "qrc:/images/controls/copy.svg"
        text: notice.running ? qsTr("Отчёт скопирован") : qsTr("Скопировать отчёт")
        onClicked: {
            Moschata.copyReport()
            notice.restart()
        }
        Timer { id: notice; interval: 1800 }
    }
    Item { Layout.fillHeight: true }
    ButtonType {
        Layout.fillWidth: true
        leftImageSource: "qrc:/images/controls/telegram.svg"
        text: qsTr("Открыть бота в Telegram")
        onClicked: Qt.openUrlExternally("https://t.me/MoschataVPN_bot")
    }
}
