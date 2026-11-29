import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts

Item {
    id: root
    Layout.fillWidth: true
    Layout.minimumWidth: 0
    Layout.maximumWidth: Number.POSITIVE_INFINITY

    implicitHeight: 36

    readonly property real availableTabsWidth: Math.max(
        0,
        root.width - decksLabel.width - 8 - addButton.width - 6
    )

    readonly property real deckTabWidth: Math.max(
        90,
        Math.min(
            180,
            Math.floor(
                (root.availableTabsWidth
                    - Math.max(0, strip.count - 1) * strip.spacing)
                / Math.max(1, strip.count)
            )
        )
    )
    property var controller: null
    signal tabSelected(string id)
    signal tabCloseRequested(string id)
    signal newTabRequested()
    Label {
        id: decksLabel
        text: "DECKS"
        color: "#9aa0aa"
        font.pixelSize: 10
        font.letterSpacing: 1
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
    }
    ListView {
        id: strip
        objectName: "deckTabStrip"
        anchors.left: decksLabel.right
        anchors.leftMargin: 8
        anchors.verticalCenter: parent.verticalCenter

        height: 36

        width: Math.min(
            root.availableTabsWidth,
            strip.count * root.deckTabWidth
                + Math.max(0, strip.count - 1) * strip.spacing
        )
        orientation: ListView.Horizontal
        spacing: 5
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: root.controller ? root.controller.tabs : []
        delegate: Rectangle {
            id: chip

            required property var modelData

            readonly property bool selected: !!root.controller
                && modelData.id === root.controller.activeDeckTabId

            width: root.deckTabWidth
            height: 36
            radius: 6
            color: selected ? "#303b4c" : chipMouse.containsMouse ? "#2c3037" : "#24272d"
            border.color: selected ? "#536b8b" : "#353941"
            Accessible.name: String(modelData.name)
            MouseArea {
                id: chipMouse
                anchors.fill: parent
                hoverEnabled: true
                enabled: !!root.controller && root.controller.tabNavigationEnabled
                cursorShape: Qt.PointingHandCursor
                onClicked: root.tabSelected(chip.modelData.id)
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 11
                anchors.rightMargin: 5
                spacing: 7
                Label {
                    id: nameLabel
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: String(chip.modelData.name)
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: chip.selected ? "#edf4ff" : "#b2bccb"
                    font.pixelSize: 12
                    font.bold: chip.selected
                }
                Rectangle {
                    visible: !!chip.modelData.dirty
                    width: 5; height: 5; radius: 2.5
                    color: "#8cb9f5"
                }
                Rectangle {
                    width: 24; height: 24; radius: 4
                    color: closeMouse.containsMouse ? "#4b3941" : "transparent"
                    Label { anchors.centerIn: parent; text: "×"; color: "#b9c4d4"; font.pixelSize: 18 }
                    MouseArea {
                        id: closeMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: !!root.controller && root.controller.tabNavigationEnabled
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.tabCloseRequested(chip.modelData.id)
                    }
                    ToolTip.visible: closeMouse.containsMouse
                    ToolTip.delay: 600
                    ToolTip.text: "Close deck"
                }
            }
            Rectangle {
                visible: chip.selected
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: 5
                anchors.rightMargin: 5
                height: 2
                color: "#4d9dff"
            }
        }
        function revealActive() {
            if (!root.controller) return;
            const tabs = root.controller.tabs;
            for (let i = 0; i < tabs.length; ++i) {
                if (tabs[i].id === root.controller.activeDeckTabId) {
                    positionViewAtIndex(i, ListView.Contain);
                    return;
                }
            }
        }
        onCountChanged: Qt.callLater(revealActive)
        Connections {
            target: root.controller
            function onTabsChanged() { Qt.callLater(strip.revealActive); }
        }
    }
    Basic.Button {
        id: addButton
        anchors.left: strip.right
        anchors.leftMargin: 6
        anchors.verticalCenter: parent.verticalCenter

        width: 34
        height: 34
        enabled: !!root.controller && root.controller.tabNavigationEnabled
        text: "+"
        Accessible.name: "New deck"
        contentItem: Text {
            text: addButton.text
            color: "#e6e6e6"
            font.pixelSize: 18
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 6
            color: addButton.down ? "#3c4859" : addButton.hovered ? "#343b46" : "#2b3038"
            border.color: addButton.activeFocus ? "#4d9dff" : "#414650"
        }
        onClicked: root.newTabRequested()
        ToolTip.visible: hovered
        ToolTip.delay: 600
        ToolTip.text: "New deck (Ctrl+T)"
    }
}
