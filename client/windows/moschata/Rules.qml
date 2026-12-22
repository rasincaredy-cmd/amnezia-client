import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import Style 1.0
import "Controls2"
import "Controls2/TextTypes"

ColumnLayout {
    id: screen
    required property var info
    readonly property bool editable: info.state === "idle"
    readonly property bool picking: programs.picking
    property int expanded: -1
    spacing: 12

    function stopPicking() { programs.stopPicking() }

    H2TextType {
        text: screen.picking ? qsTr("Открытые окна") : qsTr("Исключения")
        font.pixelSize: 28
        font.weight: 620
    }
    SwitchRowType {
        objectName: "splitSwitch"
        Layout.fillWidth: true
        visible: !screen.picking
        text: qsTr("Направлять в обход VPN")
        enabled: screen.editable
        checked: screen.info.split
        onToggled: Moschata.setOption("split", checked)
    }
    SmallTextType {
        visible: !screen.picking
        Layout.fillWidth: true
        text: !screen.editable ? qsTr("Чтобы изменить исключения, отключите VPN.") :
              !screen.info.split ? qsTr("Правила сохранены, но сейчас не действуют.") :
              qsTr("Выбранные сервисы увидят IP вашего провайдера. Правила действуют в обоих режимах.")
    }
    SegmentedControlType {
        id: tabs
        objectName: "ruleTabs"
        Layout.fillWidth: true
        visible: !screen.picking
        size: screen.width < 430 ? SegmentType.Small : SegmentType.Medium
        fill: true
        model: [qsTr("Наборы"),qsTr("Сайты"),qsTr("Программы")]
        onActivated: {
            screen.expanded = -1
            domain.textField.clear()
        }
    }

    ListView {
        id: groups
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        visible: tabs.currentIndex === 0
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBarType {
            policy: groups.contentHeight > groups.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
        }
        model: screen.info.groups
        delegate: ColumnLayout {
            id: row
            required property int index
            required property var modelData
            width: groups.width - 14
            spacing: 4
            RowLayout {
                Layout.fillWidth: true
                ListItemType {
                    objectName: "group" + row.index
                    Layout.fillWidth: true
                    text: row.modelData.title
                    leftPadding: 2
                    rightPadding: 0
                    showSeparator: false
                    trailingIconSource: screen.expanded === row.index ? "qrc:/images/controls/chevron-up.svg" : "qrc:/images/controls/chevron-down.svg"
                    onClicked: {
                        screen.expanded = screen.expanded === row.index ? -1 : row.index
                        if (screen.expanded === row.index)
                            Qt.callLater(function() {groups.positionViewAtIndex(row.index,ListView.Contain)})
                    }
                }
                SwitchType {
                    enabled: screen.editable && screen.info.split
                    Accessible.name: row.modelData.title
                    checked: row.modelData.enabled
                    onToggled: Moschata.setGroup(row.modelData.key,checked)
                }
            }
            SmallTextType {
                Layout.fillWidth: true
                Layout.bottomMargin: 8
                visible: screen.expanded === row.index
                textFormat: Text.PlainText
                text: row.modelData.items.join("  ·  ")
                wrapMode: Text.Wrap
            }
            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: AmneziaStyle.color.navigationBorder
            }
        }
    }
    SmallTextType {
        visible: tabs.currentIndex === 0
        Layout.fillWidth: true
        text: qsTr("Наборы охватывают часть сервисов из белого списка. Защищённый DNS в браузере может обойти правила сайтов.")
    }
    ColumnLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 12
        visible: tabs.currentIndex === 1
        SmallTextType {
            Layout.fillWidth: true
            text: qsTr("Укажите домен или ссылку. Правило включает поддомены. Нужен системный DNS. После подключения перезапустите браузер.")
        }
        RowLayout {
            Layout.fillWidth: true
            enabled: screen.editable && screen.info.split
            TextFieldType {
                id: domain
                objectName: "siteInput"
                Layout.fillWidth: true
                placeholderText: qsTr("example.org")
                textField.onAccepted: if (add.enabled) add.clicked()
            }
            ButtonType {
                objectName: "addSite"
                id: add
                text: qsTr("Добавить")
                enabled: domain.textField.text.trim() !== ""
                onClicked: {
                    if (Moschata.addSite(domain.textField.text)) {
                        domain.textField.clear()
                        personal.positionViewAtEnd()
                    }
                }
            }
        }
        ListView {
            id: personal
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBarType {
                policy: personal.contentHeight > personal.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            }
            model: screen.info.sites
            delegate: RowLayout {
                required property int index
                required property string modelData
                width: personal.width - 14
                height: 54
                BodyTextType {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: modelData
                    elide: Text.ElideMiddle
                    wrapMode: Text.NoWrap
                }
                ButtonType {
                    size: ButtonType.Medium
                    variant: ButtonType.Tonal
                    leftImageSource: "qrc:/images/controls/trash-2.svg"
                    enabled: screen.editable
                    Accessible.name: qsTr("Удалить %1").arg(modelData)
                    onClicked: Moschata.removeSite(index)
                }
            }
            SmallTextType {
                anchors.centerIn: parent
                visible: !personal.count
                text: qsTr("Личных правил пока нет")
            }
        }
    }
    Applications {
        id: programs
        Layout.fillWidth: true
        Layout.fillHeight: true
        info: screen.info
        visible: tabs.currentIndex === 2
    }
    SmallTextType {
        visible: tabs.currentIndex !== 2 && text !== ""
        Layout.fillWidth: true
        color: AmneziaStyle.color.statusWarning
        text: screen.info.optionError
    }
}
