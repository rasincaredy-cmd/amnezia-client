import QtQuick
import QtQuick.Layouts
import Style 1.0
import "Controls2"
import "Controls2/TextTypes"

ColumnLayout {
    id: screen
    required property var info
    readonly property bool editable: info.state === "idle"
    property bool picking: false
    property var windows: []
    readonly property var paths: picking ? windows.filter(path => !info.apps.includes(path)) : info.apps
    onVisibleChanged: if (!visible) stopPicking()
    onEditableChanged: if (!editable) stopPicking()

    function stopPicking() {
        picking = false
        windows = []
        if (search) search.textField.clear()
    }

    readonly property string query: search.visible ? search.textField.text.trim().toLowerCase() : ""
    readonly property var matches: paths.filter(path => path.toLowerCase().includes(query))
    spacing: 16
    SmallTextType {
        Layout.fillWidth: true
        text: screen.picking ? qsTr("Нажмите плюс рядом с программой, чтобы добавить её в исключения. Для игры и её лаунчера могут понадобиться два правила.")
              : !screen.editable ? qsTr("Отключите VPN, чтобы изменить список.")
              : !screen.info.split ? qsTr("Исключения выключены. Список сохранён.")
              : qsTr("Личные исключения по пути к .exe. Программы из готовых наборов указаны на вкладке «Наборы».")
    }
    TextFieldType {
        id: search
        Layout.fillWidth: true
        visible: screen.paths.length > 4
        placeholderText: qsTr("Поиск по названию или пути")
        clearable: true
    }
    ListView {
        id: list
        Layout.fillHeight: true
        Layout.fillWidth: true
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: screen.matches
        opacity: screen.info.split ? 1 : 0.6
        delegate: RowLayout {
            required property string modelData
            width: list.width
            height: 66
            spacing: 12
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                BodyTextType {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    wrapMode: Text.NoWrap
                    elide: Text.ElideMiddle
                    text: modelData.split("\\").pop()
                }
                SmallTextType {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    wrapMode: Text.NoWrap
                    elide: Text.ElideMiddle
                    text: modelData
                }
            }
            ButtonType {
                enabled: screen.editable
                size: ButtonType.Medium
                variant: ButtonType.Tonal
                leftImageSource: screen.picking ? "qrc:/images/controls/plus.svg" : "qrc:/images/controls/trash-2.svg"
                Accessible.name: (screen.picking ? qsTr("Добавить %1") : qsTr("Убрать из исключений %1")).arg(modelData)
                onClicked: {
                    if (screen.picking) Moschata.addApps([modelData])
                    else Moschata.removeApp(screen.info.apps.indexOf(modelData))
                }
            }
        }
        SmallTextType {
            anchors.centerIn: parent
            visible: !list.count
            text: screen.query ? qsTr("Ничего не найдено") : screen.picking ? qsTr("Нет других открытых программ") : qsTr("Личных исключений пока нет")
        }
    }
    SmallTextType {
        Layout.fillWidth: true
        visible: text !== ""
        text: screen.info.optionError
        color: AmneziaStyle.color.statusWarning
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 10
        enabled: screen.editable && screen.info.split
        ButtonType {
            objectName: "windowPicker"
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            text: screen.picking ? qsTr("Готово · %1").arg(screen.info.apps.length) : qsTr("Из открытых окон")
            onClicked: {
                if (screen.picking) screen.stopPicking()
                else {
                    search.textField.clear()
                    screen.windows = Moschata.windowApps()
                    screen.picking = true
                }
            }
        }
        ButtonType {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            text: screen.picking ? qsTr("Обновить список") : qsTr("Выбрать .exe")
            variant: ButtonType.Secondary
            onClicked: {
                search.textField.clear()
                if (screen.picking) screen.windows = Moschata.windowApps()
                else {
                    Moschata.chooseApps()
                    list.positionViewAtEnd()
                }
            }
        }
    }
}
