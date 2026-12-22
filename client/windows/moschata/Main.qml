import QtQuick.Controls
import QtQuick
import QtQuick.Layouts
import Style 1.0
import "Controls2"
import "Controls2/TextTypes"

ApplicationWindow {
    id: root
    width: 864
    height: 592
    minimumWidth: 450
    minimumHeight: 552
    visible: false
    title: qsTr("Moschata VPN")
    color: AmneziaStyle.color.bgBase
    readonly property var info: Moschata.view
    readonly property bool setup: !info.saved
    readonly property bool picking: applications.picking
    property int page: 0

    Component.onCompleted: AmneziaStyle.color.moschata = true

    function navigate(index) {
        if (page === index) return
        subscription.reset()
        page = index
    }

    onClosing: function(event) {
        if (info.trayAvailable && info.toTray) {
            event.accepted = false
            subscription.reset()
            hide()
        }
    }

    Shortcut {
        sequence: "Escape"
        enabled: root.page !== 0 || subscription.editing
        onActivated: {
            if (root.picking) applications.stopPicking()
            else if (subscription.editing) subscription.reset()
            else root.navigate(0)
        }
    }

    Connections {
        target: Moschata
        function onSubscribed() {
            if (subscription.importing) root.page = 0
            subscription.reset()
        }
    }

    Navigation {
        id: navigation
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: root.width < 730 ? 66 : 214
        page: root.page
        info: root.info
        onNavigate: index => root.navigate(index)
    }

    Item {
        anchors.left: navigation.right
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        readonly property int inset: width < 500 ? 20 : 36

        Connection {
            anchors.fill: parent
            visible: !root.setup && root.page === 0
            info: root.info
            inset: parent.inset
            onNavigate: index => root.navigate(index)
            onConfigureRelay: {
                settings.tab = 1
                root.navigate(2)
            }
        }
        Rules {
            id: applications
            anchors.fill: parent
            anchors.margins: parent.inset
            visible: root.page === 1
            info: root.info
        }
        Options {
            id: settings
            anchors.fill: parent
            anchors.margins: parent.inset
            visible: root.page === 2
            info: root.info
        }
        Help {
            anchors.fill: parent
            anchors.margins: parent.inset
            visible: root.page === 3
            info: root.info
        }
        Subscription {
            id: subscription
            anchors.fill: parent
            visible: root.page === 4 || (root.setup && root.page === 0)
            info: root.info
            inset: parent.inset
            onHome: root.navigate(0)
        }
    }
}
