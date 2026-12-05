import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    color: "#1b1d21"
    implicitWidth: 470
    implicitHeight: 700

    readonly property color accent: "#4aa3ff"
    readonly property color okColor: "#3ecf7a"
    readonly property color warnColor: "#f0a340"
    readonly property color panel: "#24272c"
    readonly property color text1: "#e8eaed"
    readonly property color text2: "#9aa0a6"

    property string searchDataContext: cardDatabase.imageContext()

    Connections {
        target: cardDatabase

        function onCardDataChanged() {
            var context = cardDatabase.imageContext();

            if (root.searchDataContext !== context)
                bridge.clearFilter();

            root.searchDataContext = context;

            if (cardSearchPopup.visible)
                cardSearchPopup.runSearch();

            if (advSearchPopup.visible) {
                advSearchPopup.reloadLists();
                advSearchPopup.recount();
            }
        }
    }

    component FilterCombo: ComboBox {
        id: fc
        Layout.fillWidth: true
        implicitHeight: 32
        font.pixelSize: 12

        background: Rectangle {
            radius: 6
            color: "#24272c"
            border.width: 1
            border.color: (fc.activeFocus || fc.popup.visible) ? "#4aa3ff" : "#3a3f46"
        }
        contentItem: TextField {
            leftPadding: 10
            rightPadding: 24
            text: fc.editable ? fc.editText : fc.displayText
            enabled: fc.editable
            selectByMouse: true
            color: "#e8eaed"
            font: fc.font
            verticalAlignment: Text.AlignVCenter
            background: null
        }
        indicator: Text {
            x: fc.width - width - 10
            anchors.verticalCenter: parent.verticalCenter
            text: "▾"
            color: "#9aa0a6"
            font.pixelSize: 12
        }
        delegate: ItemDelegate {
            required property var modelData
            required property int index
            width: fc.width - 8
            highlighted: fc.highlightedIndex === index
            contentItem: Text {
                text: modelData
                color: "#e8eaed"
                font.pixelSize: 12
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                radius: 4
                color: highlighted ? "#2c3033" : "transparent"
            }
        }
        popup: Popup {
            y: fc.height + 2
            width: fc.width
            padding: 4
            implicitHeight: Math.min(contentItem.implicitHeight + 8, 260)
            contentItem: ListView {
                clip: true
                implicitHeight: contentHeight
                model: fc.popup.visible ? fc.delegateModel : null
                currentIndex: fc.highlightedIndex
                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AlwaysOn
                }
            }
            background: Rectangle {
                radius: 6
                color: "#24272c"
                border.width: 1
                border.color: "#3a3f46"
            }
        }
    }

    component SmallButton: Button {
        id: sb
        property bool primary: false
        implicitHeight: 26
        implicitWidth: sbText.implicitWidth + 18
        background: Rectangle {
            radius: 6
            opacity: sb.enabled ? 1 : 0.4
            color: sb.primary ? (sb.down ? Qt.darker("#4aa3ff", 1.3) : sb.hovered ? Qt.lighter("#4aa3ff", 1.1) : "#4aa3ff") : (sb.down ? "#111315" : sb.hovered ? "#2c3033" : "transparent")
            border.width: sb.primary ? 0 : 1
            border.color: sb.hovered ? "#4aa3ff" : "#3a3f46"
        }
        contentItem: Text {
            id: sbText
            text: sb.text
            color: sb.primary ? "white" : "#e8eaed"
            font.pixelSize: 11
            font.bold: sb.primary
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    component FilterField: TextField {
        id: ff
        Layout.fillWidth: true
        color: "#e8eaed"
        placeholderTextColor: "#9aa0a6"
        font.pixelSize: 12
        selectByMouse: true
        background: Rectangle {
            radius: 6
            color: "#24272c"
            border.width: 1
            border.color: ff.activeFocus ? "#4aa3ff" : "#3a3f46"
        }
    }

    component RangeRow: RowLayout {
        id: rr
        property string label
        property alias minText: minF.text
        property alias maxText: maxF.text
        signal edited
        spacing: 6
        Label {
            text: rr.label
            color: "#9aa0a6"
            font.pixelSize: 12
            Layout.preferredWidth: 40
        }
        FilterField {
            id: minF
            placeholderText: "min"
            validator: IntValidator {
                bottom: 0
            }
            onTextChanged: rr.edited()
        }
        Label {
            text: "–"
            color: "#9aa0a6"
        }
        FilterField {
            id: maxF
            placeholderText: "max"
            validator: IntValidator {
                bottom: 0
            }
            onTextChanged: rr.edited()
        }
    }

    function baseCode(code) {
        var m = /^(.+?-[A-Za-z]*\d+)/.exec(code || "");
        return m ? m[1] : (code || "");
    }
    function looksLikeCode(t) {
        return /^[A-Za-z0-9]+\/[A-Za-z0-9]+-[A-Za-z0-9]+$/.test(t);
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 46
            Layout.fillHeight: false
            radius: 10
            color: root.panel
            RowLayout {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 8

                Label {
                    text: bridge.summaryText
                    color: root.text1
                    font.pixelSize: 13
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    Layout.minimumWidth: 80
                }

                Button {
                    id: indexSelector
                    Layout.preferredWidth: 120
                    Layout.maximumWidth: 120
                    Layout.minimumWidth: 120
                    implicitHeight: 30
                    enabled: true
                    onClicked: {
                        indexPopup.opened ? indexPopup.close() : indexPopup.open();
                    }

                    contentItem: Text {
                        text: {
                            if (!catalog.activeIndexId)
                                return "Select index…";
                            return catalog.activeIndexName || catalog.activeIndexId;
                        }
                        color: root.text1
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        verticalAlignment: Text.AlignVCenter
                        horizontalAlignment: Text.AlignHCenter
                    }
                    background: Rectangle {
                        radius: 7
                        color: indexSelector.down ? "#111315" : indexSelector.hovered ? "#2c3033" : "#212427"
                        border.width: 1
                        border.color: indexSelector.hovered ? "#F1F1F1" : root.accent
                    }

                    Popup {
                        id: indexPopup
                        y: indexSelector.height + 4
                        x: indexSelector.width - width
                        width: 260
                        padding: 6
                        focus: true

                        onOpened: {
                            searchField.text = "";
                            searchField.forceActiveFocus();
                        }
                        onClosed: installedIndexes.setFilterFixedString("")

                        background: Rectangle {
                            radius: 8
                            color: Qt.lighter(root.panel, 1.25)
                            border.width: 1
                            border.color: root.panel
                        }

                        contentItem: ColumnLayout {
                            spacing: 6
                            TextField {
                                id: searchField
                                Layout.fillWidth: true
                                placeholderText: "Search…"
                                placeholderTextColor: root.text2
                                color: root.text1
                                onTextChanged: installedIndexes.setFilterFixedString(text)
                                background: Rectangle {
                                    color: Qt.lighter(root.panel, 1.25)
                                }
                            }
                            ListView {
                                id: idxList
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.min(contentHeight, 260)
                                clip: true
                                model: installedIndexes
                                delegate: ItemDelegate {
                                    width: idxList.width
                                    contentItem: Text {
                                        text: model.name
                                        color: root.text1
                                        font.pixelSize: 14
                                        verticalAlignment: Text.AlignVCenter
                                        elide: Text.ElideRight
                                    }
                                    highlighted: model.idStr === catalog.activeIndexId
                                    onClicked: {
                                        catalog.useById(model.idStr);
                                        indexPopup.close();
                                    }
                                    background: Rectangle {
                                        radius: 5
                                        color: parent.highlighted ? Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.20) : parent.hovered ? Qt.lighter(root.panel, 1.5) : "transparent"
                                    }
                                }
                                ScrollBar.vertical: ScrollBar {}
                            }
                        }
                    }
                }

                Button {
                    text: "Export .txt"
                    implicitHeight: 30
                    onClicked: bridge.exportDeck()
                    background: Rectangle {
                        radius: 7
                        color: parent.down ? Qt.darker(root.accent, 1.3) : parent.hovered ? Qt.lighter(root.accent, 1.1) : root.accent
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "white"
                        font.bold: true
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }

        // ── selections (collapsible height, never eats the candidate area) ─
        Label {
            text: "Cards on image"
            color: root.text2
            font.pixelSize: 11
            Layout.fillHeight: false
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(110, Math.max(38, selView.count * 34 + 12))
            Layout.fillHeight: false
            radius: 10
            color: root.panel
            clip: true
            ListView {
                id: selView
                WheelHandler {
                    onWheel: event => {
                        selView.contentY = Math.max(0, Math.min(selView.contentHeight - selView.height, selView.contentY - event.angleDelta.y));
                        event.accepted = true;
                    }
                }
                anchors.fill: parent
                anchors.margins: 6
                model: selModel
                spacing: 3
                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                }
                delegate: Rectangle {
                    width: ListView.view.width
                    height: 31
                    radius: 6
                    color: index === bridge.currentIndex ? Qt.rgba(0.29, 0.64, 1, 0.22) : "transparent"
                    Behavior on color {
                        ColorAnimation {
                            duration: 110
                        }
                    }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 8
                        Rectangle {
                            width: 8
                            height: 8
                            radius: 4
                            color: confirmed ? root.okColor : root.warnColor
                        }
                        Label {
                            text: number + ".  " + label
                            color: confirmed ? root.okColor : root.text1
                            font.pixelSize: 12
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: bridge.selectCard(index)
                    }
                }
            }
        }

        // ── crop preview + confirmed state + quantity ──────────────────────
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 150
            Layout.fillHeight: false
            radius: 10
            color: root.panel
            RowLayout {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 12

                Rectangle {
                    Layout.preferredWidth: 96
                    Layout.fillHeight: true
                    radius: 8
                    color: "#111318"
                    border.color: "#33373d"
                    border.width: 1
                    clip: true
                    MouseArea {
                        id: imageArea
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        hoverEnabled: true
                        onClicked: bridge.openCompare()
                        Image {
                            id: cropImage
                            anchors.fill: parent
                            anchors.margins: 4
                            fillMode: Image.PreserveAspectFit
                            cache: true
                            source: bridge.currentIndex >= 0 ? "image://crop/current?rev=" + bridge.cropRev : ""
                        }

                        Rectangle {
                            width: parent.width
                            height: parent.height
                            anchors.centerIn: parent
                            color: Qt.rgba(0, 0, 0, 0.50)

                            Text {
                                text: "Click to expand"
                                color: "yellow"
                                font.pixelSize: 12
                                opacity: imageArea.containsMouse ? 1.0 : 0.0
                            }
                        }

                        Rectangle {
                            id: dropdownBar
                            width: parent.width
                            anchors.margins: 4
                            anchors.bottom: parent.bottom
                            height: 28
                            color: Qt.rgba(0, 0, 0, 0.50)
                            radius: 12

                            y: imageArea.containsMouse ? 0 : height
                            opacity: imageArea.containsMouse ? 1.0 : 0.0

                            Behavior on y {
                                NumberAnimation {
                                    duration: 200
                                    easing.type: Easing.OutCubic
                                }
                            }
                            Behavior on opacity {
                                NumberAnimation {
                                    duration: 150
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.ArrowCursor
                            }

                            // Rotate image buttons
                            Row {
                                anchors.centerIn: parent
                                spacing: 20

                                Rectangle {
                                    width: 26
                                    height: 26
                                    radius: 13
                                    color: leftBtnArea.containsMouse ? Qt.rgba(1, 1, 1, 0.2) : "transparent"

                                    Image {
                                        anchors.centerIn: parent
                                        source: "qrc:/icon/rotate_l.svg"
                                        sourceSize: Qt.size(20, 20)
                                    }

                                    MouseArea {
                                        id: leftBtnArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: bridge.rotateCardRequested(bridge.currentIndex, -90)
                                    }
                                }

                                Rectangle {
                                    width: 26
                                    height: 26
                                    radius: 13
                                    color: rightBtnArea.containsMouse ? Qt.rgba(1, 1, 1, 0.2) : "transparent"

                                    Image {
                                        anchors.centerIn: parent
                                        source: "qrc:/icon/rotate_r.svg"
                                        sourceSize: Qt.size(20, 20)
                                    }

                                    MouseArea {
                                        id: rightBtnArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: bridge.rotateCardRequested(bridge.currentIndex, 90)
                                    }
                                }
                            }
                        }
                    }
                    Label {
                        anchors.centerIn: parent
                        visible: bridge.currentIndex < 0
                        text: "no card\nselected"
                        color: root.text2
                        font.pixelSize: 10
                        horizontalAlignment: Text.AlignHCenter
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 6
                    Label {
                        text: "Your crop"
                        color: root.text2
                        font.pixelSize: 11
                    }
                    Label {
                        text: bridge.confirmedText
                        color: bridge.isConfirmed ? root.okColor : root.warnColor
                        font.pixelSize: 14
                        font.bold: true
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    RowLayout {
                        spacing: 5
                        Label {
                            text: "Copies"
                            color: root.text2
                            font.pixelSize: 11
                        }
                        Repeater {
                            model: 4
                            Rectangle {
                                required property int index
                                width: 32
                                height: 28
                                radius: 6
                                opacity: bridge.isConfirmed ? 1 : 0.3
                                color: (index + 1) === bridge.quantity ? root.accent : "#2e3238"
                                Behavior on color {
                                    ColorAnimation {
                                        duration: 100
                                    }
                                }
                                Label {
                                    anchors.centerIn: parent
                                    text: "x" + (index + 1)
                                    color: (index + 1) === bridge.quantity ? "white" : root.text2
                                    font.pixelSize: 11
                                    font.bold: true
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    enabled: bridge.isConfirmed
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: bridge.setQuantity(index + 1)
                                }
                            }
                        }
                        Rectangle {
                            width: 64
                            height: 28
                            radius: 6
                            opacity: bridge.isConfirmed ? 1 : 0.3
                            color: bridge.quantity > 4 ? root.accent : customQuantityMouse.containsMouse ? "#3b424d" : "#2e3238"
                            border.color: "#48515e"
                            Label {
                                anchors.centerIn: parent
                                text: bridge.quantity > 4 ? "×" + bridge.quantity : "Custom"
                                color: bridge.quantity > 4 ? "white" : root.text1
                                font.pixelSize: 11
                                font.bold: true
                            }
                            MouseArea {
                                id: customQuantityMouse
                                anchors.fill: parent
                                enabled: bridge.isConfirmed && bridge.currentIndex >= 0
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: quantityPopup.showForSelection()
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: false
            spacing: 6
            Label {
                text: "Top matches"
                color: root.text2
                font.pixelSize: 11
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Label {
                text: candModel.totalCount > candView.count ? candView.count + " of " + candModel.totalCount : candView.count + " results"
                color: root.text2
                font.pixelSize: 11
            }
            SmallButton {
                id: searchBtn
                text: "Find card"
                enabled: bridge.currentIndex >= 0
                onClicked: {
                    var top = candView.count > 0 ? candView.itemAtIndex(0) : null;
                    cardSearchPopup.openFor(top ? top.code : "");
                }
            }
            SmallButton {
                text: "Advanced search"
                enabled: bridge.currentIndex >= 0
                onClicked: advSearchPopup.open()
            }
        }

        Rectangle {
            visible: bridge.filterSummary !== ""
            Layout.fillWidth: true
            Layout.fillHeight: false
            Layout.preferredHeight: 32
            radius: 7
            color: Qt.rgba(0.29, 0.64, 1, 0.14)
            border.width: 1
            border.color: Qt.rgba(0.29, 0.64, 1, 0.45)
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 4
                spacing: 6
                Label {
                    text: "Filtered: " + bridge.filterSummary
                    color: root.text1
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                SmallButton {
                    text: "Clear"
                    onClicked: bridge.clearFilter()
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 220
            radius: 10
            color: root.panel
            clip: true

            Label {
                anchors.centerIn: parent
                visible: candView.count === 0
                width: parent.width - 40
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                color: root.text2
                font.pixelSize: 12
                text: bridge.currentIndex < 0 ? "Select cards on the image, then press Detect." : "No results for this card yet — press Detect."
            }

            ListView {
                id: candView
                anchors.fill: parent
                anchors.margins: 8
                model: candModel
                spacing: 8
                clip: true
                reuseItems: true
                WheelHandler {
                    onWheel: event => {
                        candView.contentY = Math.max(0, Math.min(candView.contentHeight - candView.height, candView.contentY - event.angleDelta.y));
                        event.accepted = true;
                    }
                }

                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                }
                footer: Item {
                    width: candView.width
                    height: candModel.canLoadMore ? 54 : 0
                    visible: candModel.canLoadMore
                    SmallButton {
                        anchors.centerIn: parent
                        text: "Load " + Math.min(15, candModel.totalCount - candView.count) + " more" + "  (" + (candModel.totalCount - candView.count) + " left)"
                        onClicked: candModel.loadMore()
                    }
                }
                delegate: Rectangle {
                    id: delegateRoot
                    width: ListView.view.width
                    height: 126
                    radius: 10
                    color: isConfirmed ? Qt.rgba(0.24, 0.81, 0.48, 0.16) : "#2b2f35"
                    border.color: isConfirmed ? root.okColor : "transparent"
                    border.width: isConfirmed ? 2 : 0
                    Behavior on color {
                        ColorAnimation {
                            duration: 120
                        }
                    }

                    property string code: deckCode
                    property var _cardData: ({})
                    readonly property bool missingCardData: code !== "" && !dataLoading && fetchFailed
                    property bool imageFallback: cardDatabase.imageUsesOtherRarity(code)

                    readonly property bool dataFallback: !!_cardData.dataFallbackUsed

                    readonly property bool usingOtherRarity: imageFallback || dataFallback

                    readonly property string fallbackMessage: {
                        if (imageFallback && dataFallback)
                            return "Using another rarity's image and card data.";

                        if (imageFallback)
                            return "Using another rarity's image.";

                        return "Using another rarity's card data.";
                    }
                    property bool isOfficial: _cardData.source === "official"
                    property bool imageLoaded: false
                    property bool fetchFailed: false
                    property string failReason: ""
                    property bool dataLoading: false

                    function refreshCardData() {
                        if (code)
                            _cardData = cardDatabase.cardDataFor(code);
                    }

                    onCodeChanged: {
                        _cardData = ({});
                        fetchFailed = false;
                        failReason = "";
                        imageLoaded = false;
                        imageFallback = cardDatabase.imageUsesOtherRarity(code);
                        if (code) {
                            dataLoading = true;
                            cardDatabase.ensureCardData(code);
                        }
                    }

                    Component.onCompleted: {
                        if (code) {
                            cardDatabase.ensureCardData(code);
                        }
                    }

                    Connections {
                        target: cardDatabase
                        function onCardReady(c) {
                            if (c === delegateRoot.code && !delegateRoot.imageLoaded) {
                                delegateRoot.dataLoading = false;
                                delegateRoot.fetchFailed = false;
                                delegateRoot.refreshCardData();
                                delegateRoot.imageLoaded = true;
                            }
                        }
                        function onCardFetchFailed(c, reason) {
                            if (c === delegateRoot.code) {
                                delegateRoot.dataLoading = false;
                                delegateRoot.fetchFailed = true;
                                delegateRoot.failReason = reason;
                            }
                        }
                        function onImageFallbackChanged(c) {
                            if (c.toUpperCase() === delegateRoot.code.toUpperCase()) {
                                delegateRoot.imageFallback = cardDatabase.imageUsesOtherRarity(c);
                            }
                        }
                        function onCardDataChanged() {
                            delegateRoot.dataLoading = false;
                            delegateRoot.fetchFailed = false;
                            delegateRoot.failReason = "";
                            delegateRoot.imageLoaded = false;

                            delegateRoot.imageFallback = cardDatabase.imageUsesOtherRarity(delegateRoot.code);

                            delegateRoot.refreshCardData();

                            if (delegateRoot.code)
                                cardDatabase.ensureCardData(delegateRoot.code);
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 9
                        spacing: 10

                        Rectangle {
                            Layout.preferredWidth: 80
                            Layout.fillHeight: true
                            radius: 6
                            color: "#0e1013"
                            clip: true
                            Image {
                                id: candImg
                                anchors.fill: parent
                                anchors.margins: 2

                                fillMode: Image.PreserveAspectFit
                                asynchronous: true
                                cache: true

                                smooth: true
                                mipmap: false

                                sourceSize: Qt.size(
                                    Math.max(1, Math.ceil(width)),
                                    Math.max(1, Math.ceil(height))
                                )

                                source: {
                                    var revision = cardDatabase.dataRevision;
                                    return cardDatabase.cardImageSource(deckCode);
                                }

                                visible: !delegateRoot.fetchFailed && status === Image.Ready
                            }
                            BusyIndicator {
                                anchors.centerIn: parent
                                width: 20
                                height: 20
                                running: !delegateRoot.fetchFailed && (delegateRoot.dataLoading || candImg.status === Image.Loading)
                                visible: running
                            }
                            Text {
                                anchors.centerIn: parent
                                width: parent.width - 6
                                visible: delegateRoot.fetchFailed
                                text: delegateRoot.failReason
                                color: "#9aa0a6"
                                font.pixelSize: 9
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                            }
                            // Highlight the thumbnail on hover.
                            Rectangle {
                                anchors.fill: parent
                                radius: 6
                                color: "transparent"
                                border.width: thumbnailArea.containsMouse ? 2 : 0
                                border.color: root.accent
                            }

                            Rectangle {
                                anchors.fill: parent
                                radius: 6
                                color: "#88000000"

                                opacity: thumbnailArea.containsMouse ? 1 : 0
                                visible: opacity > 0

                                Behavior on opacity {
                                    NumberAnimation {
                                        duration: 120
                                    }
                                }

                                Column {
                                    anchors.centerIn: parent
                                    spacing: 4

                                    Text {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        text: "↗"
                                        color: "white"
                                        font.pixelSize: 23
                                    }

                                    Text {
                                        text: "Compare"
                                        color: "white"
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                    }
                                }
                            }

                            MouseArea {
                                id: thumbnailArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor

                                onClicked: {
                                    cardPageBrowser.openCompareAt(index);
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 3
                            RowLayout {
                                spacing: 6
                                Rectangle {
                                    width: 22
                                    height: 17
                                    radius: 4
                                    color: rank <= 3 ? root.accent : "#3a3f46"
                                    Label {
                                        anchors.centerIn: parent
                                        text: rank > 0 ? rank : "✎"
                                        color: "white"
                                        font.pixelSize: 10
                                        font.bold: true
                                    }
                                }
                                Label {
                                    text: deckCode
                                    color: root.text1
                                    font.pixelSize: 14
                                    font.bold: true
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                Button {
                                    id: warningButton

                                    visible: delegateRoot.usingOtherRarity || delegateRoot.missingCardData
                                    Layout.preferredWidth: 24
                                    Layout.preferredHeight: 24
                                    Layout.alignment: Qt.AlignVCenter

                                    padding: 0
                                    hoverEnabled: true

                                    onClicked: {
                                        warningTooltip.close();
                                        cardPageBrowser.openOfficialCard(delegateRoot.code);
                                    }

                                    background: Rectangle {
                                        radius: 9
                                        color: warningButton.down ? "#61451d" : warningButton.hovered ? "#49371f" : "#30291d"

                                        border.width: 1
                                        border.color: warningButton.hovered ? "#e8ad48" : "#69502b"

                                        Behavior on color {
                                            ColorAnimation {
                                                duration: 120
                                            }
                                        }
                                    }

                                    contentItem: Text {
                                        text: "!"
                                        color: "#ffc66d"
                                        font.pixelSize: 16
                                        font.weight: Font.DemiBold
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }

                                    ToolTip {
                                        id: warningTooltip
                                        parent: warningButton
                                        visible: warningButton.visible && warningButton.hovered && !warningButton.down

                                        delay: 120
                                        timeout: -1
                                        width: 290
                                        padding: 14
                                        margins: 8

                                        x: warningButton.width - width
                                        y: -implicitHeight - 8

                                        background: Rectangle {
                                            color: "#23272f"
                                            radius: 12
                                            border.width: 1
                                            border.color: "#414854"
                                        }

                                        contentItem: Column {
                                            spacing: 8

                                            Text {
                                                width: parent.width
                                                text: delegateRoot.missingCardData ? "Card data unavailable" : "Different rarity used"
                                                color: "#ffc66d"
                                                font.pixelSize: 13
                                                font.weight: Font.DemiBold
                                                wrapMode: Text.WordWrap
                                            }

                                            Text {
                                                width: parent.width

                                                text: {
                                                    if (delegateRoot.dataFallback && delegateRoot.imageFallback) {
                                                        return "EncoreDecks is missing this card. " + "The image and card data use another rarity.";
                                                    }

                                                    if (delegateRoot.imageFallback) {
                                                        return "EncoreDecks is missing this card's image. " + "The image uses another rarity.";
                                                    }

                                                    if (delegateRoot.missingCardData) {
                                                        return "Set missing in local database. " + "You will need to download it in the card lists.";
                                                    }

                                                    return "EncoreDecks is missing this card data. " + "The data uses another rarity.";
                                                }

                                                color: "#e1e5eb"
                                                font.pixelSize: 12
                                                wrapMode: Text.WordWrap
                                            }

                                            Rectangle {
                                                width: parent.width
                                                height: 1
                                                color: "#3a414c"
                                            }

                                            Text {
                                                width: parent.width
                                                text: "Click the button to view the official card page"
                                                color: "#9ebfe8"
                                                font.pixelSize: 11
                                                wrapMode: Text.WordWrap
                                            }
                                        }
                                    }
                                }
                            }
                            Label {
                                text: cardId
                                color: root.text2
                                font.pixelSize: 10
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            RowLayout {
                                spacing: 8
                                visible: score >= 0
                                Rectangle {
                                    width: 96
                                    height: 6
                                    radius: 3
                                    color: "#3a3f46"
                                    Rectangle {
                                        width: parent.width * Math.max(0, Math.min(1, score))
                                        height: parent.height
                                        radius: 3
                                        color: score > 0.7 ? root.okColor : score > 0.6 ? root.accent : root.warnColor
                                    }
                                }
                                Label {
                                    text: score.toFixed(4)
                                    color: root.text2
                                    font.pixelSize: 10
                                }
                            }
                            Item {
                                Layout.fillHeight: true
                            }
                        }

                        Button {
                            Layout.preferredWidth: 104
                            Layout.preferredHeight: 34
                            text: isConfirmed ? "✓ Confirmed" : "Confirm"
                            onClicked: bridge.confirm(index)
                            background: Rectangle {
                                radius: 7
                                color: isConfirmed ? root.okColor : parent.down ? Qt.darker(root.accent, 1.3) : parent.hovered ? Qt.lighter(root.accent, 1.15) : "#3a3f46"
                                Behavior on color {
                                    ColorAnimation {
                                        duration: 100
                                    }
                                }
                            }
                            contentItem: Text {
                                text: parent.text
                                color: "white"
                                font.bold: true
                                font.pixelSize: 12
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }
            }
        }
    }

    Popup {
        id: cardSearchPopup
        parent: root
        x: 12
        y: 60
        width: root.width - 24
        height: Math.min(root.height - 72, 480)
        modal: true
        focus: true
        padding: 12

        property var results: []

        function openFor(code) {
            cardSearchField.text = root.baseCode(code);
            open();
        }
        function runSearch() {
            results = cardDatabase.searchCards(cardSearchField.text, 40);
        }
        function pick(code) {
            bridge.confirmCode(code);
            close();
        }

        onOpened: {
            cardSearchField.forceActiveFocus();
            cardSearchField.selectAll();
            runSearch();
        }

        background: Rectangle {
            radius: 10
            color: Qt.lighter(root.panel, 1.15)
            border.width: 1
            border.color: "#3a3f46"
        }

        contentItem: ColumnLayout {
            spacing: 8

            Label {
                text: "Find a card"
                color: root.text1
                font.pixelSize: 13
                font.bold: true
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "Search your card data by code or name. To use a card that isn't in " + "your data, type its exact code."
                color: root.text2
                font.pixelSize: 11
            }

            TextField {
                id: cardSearchField
                Layout.fillWidth: true
                placeholderText: "e.g. RWBY/WX03-077"
                placeholderTextColor: root.text2
                color: root.text1
                background: Rectangle {
                    radius: 7
                    color: root.panel
                    border.width: 1
                    border.color: cardSearchField.activeFocus ? root.accent : "#3a3f46"
                }
                onTextChanged: searchDebounce.restart()
                onAccepted: {
                    var t = text.trim().toUpperCase();
                    if (root.looksLikeCode(t))
                        cardSearchPopup.pick(t);
                }
                Timer {
                    id: searchDebounce
                    interval: 200
                    onTriggered: cardSearchPopup.runSearch()
                }
            }

            Rectangle {
                id: exactRow
                readonly property string typed: cardSearchField.text.trim().toUpperCase()
                readonly property bool inResults: {
                    for (var i = 0; i < cardSearchPopup.results.length; ++i)
                        if (cardSearchPopup.results[i].cardCode.toUpperCase() === typed)
                            return true;
                    return false;
                }
                visible: root.looksLikeCode(typed) && !inResults
                Layout.fillWidth: true
                Layout.preferredHeight: 46
                radius: 8
                color: exactArea.containsMouse ? "#2c3033" : root.panel
                border.width: 1
                border.color: root.accent
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 1
                    Label {
                        text: "Use \u201C" + exactRow.typed + "\u201D"
                        color: root.accent
                        font.pixelSize: 12
                        font.bold: true
                    }
                    Label {
                        text: "Not in your data. Another EncoreDecks rarity will be tried."
                        color: root.text2
                        font.pixelSize: 10
                    }
                }
                MouseArea {
                    id: exactArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: cardSearchPopup.pick(exactRow.typed)
                }
            }

            ListView {
                id: searchList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 4
                model: cardSearchPopup.results
                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                }

                delegate: Rectangle {
                    width: searchList.width
                    height: 58
                    radius: 7
                    color: rowArea.containsMouse ? "#2c3033" : "#2b2f35"

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 6
                        spacing: 10
                        Rectangle {
                            Layout.preferredWidth: 34
                            Layout.fillHeight: true
                            radius: 4
                            color: "#0e1013"
                            clip: true
                            Image {
                                anchors.fill: parent
                                anchors.margins: 1
                                fillMode: Image.PreserveAspectFit
                                asynchronous: true
                                source: {
                                    var revision = cardDatabase.dataRevision;
                                    return cardDatabase.cardImageSource(modelData.cardCode);
                                }
                                smooth: true
                                mipmap: false

                                sourceSize: Qt.size(
                                    Math.max(1, Math.ceil(width)),
                                    Math.max(1, Math.ceil(height))
                                )
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                text: modelData.cardCode
                                color: root.text1
                                font.pixelSize: 12
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Label {
                                text: (modelData.name || "—") + (modelData.rarity ? "  ·  " + modelData.rarity : "")
                                color: root.text2
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }
                    }
                    MouseArea {
                        id: rowArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: cardSearchPopup.pick(modelData.cardCode)
                    }
                }
            }

            Label {
                visible: searchList.count === 0 && !exactRow.visible
                text: cardSearchField.text.trim().length < 2 ? "Type at least 2 characters." : "No matching cards in your data."
                color: root.text2
                font.pixelSize: 11
                Layout.alignment: Qt.AlignHCenter
            }
        }
    }
    Popup {
        id: advSearchPopup
        parent: root
        x: 12
        y: 60
        width: root.width - 24
        height: Math.min(root.height - 72, 640)
        modal: true
        focus: true
        padding: 14

        property int matchCount: 0
        property var colors: []
        property var selectedTypes: []
        property var traitModel: ["Any"]
        property var triggerModel: ["Any", "None"]
        property var traitList: []

        function toggleCardType(code) {
            if (code === "") {
                selectedTypes = [];
                scheduleRecount();
                return;
            }

            if (["CH", "EV", "CX"].indexOf(code) < 0)
                return;

            var selected = selectedTypes.filter(function (value) {
                return value === "CH" || value === "EV" || value === "CX";
            });

            var position = selected.indexOf(code);

            if (position >= 0)
                selected.splice(position, 1);
            else
                selected.push(code);

            selectedTypes = selected;
            scheduleRecount();
        }
        function traitValue() {
            return fTrait.text.trim();
        }
        function triggerValue() {
            if (fTrigger.currentIndex <= 0)
                return "";
            if (fTrigger.currentIndex === 1)
                return "none";
            return fTrigger.currentText;
        }
        function reloadLists() {
            var sets = bridge.indexSetCodes();
            traitList = cardDatabase.distinctTraits(sets);
            var trig = fTrigger.currentText;
            triggerModel = ["Any", "None"].concat(cardDatabase.distinctTriggers(sets));
            fTrigger.currentIndex = Math.max(0, fTrigger.find(trig));
        }

        readonly property var colorChoices: [
            {
                code: "YELLOW",
                swatch: "#e8c547"
            },
            {
                code: "GREEN",
                swatch: "#3ecf7a"
            },
            {
                code: "RED",
                swatch: "#e5484d"
            },
            {
                code: "BLUE",
                swatch: "#4aa3ff"
            },
            {
                code: "PURPLE",
                swatch: "#a371f7"
            }
        ]
        readonly property var typeChoices: [
            {
                code: "",
                label: "Any"
            },
            {
                code: "CH",
                label: "Character"
            },
            {
                code: "EV",
                label: "Event"
            },
            {
                code: "CX",
                label: "Climax"
            }
        ]

        function filters() {
            return {
                name: fName.text,
                code: fCode.text,
                text: fText.text,
                trait: traitValue(),
                rarity: fRarity.text,
                trigger: triggerValue(),
                cardType: advSearchPopup.selectedTypes,
                colors: colors,
                levelMin: fLevel.minText,
                levelMax: fLevel.maxText,
                costMin: fCost.minText,
                costMax: fCost.maxText,
                powerMin: fPower.minText,
                powerMax: fPower.maxText,
                soulMin: fSoul.minText,
                soulMax: fSoul.maxText
            };
        }
        function hasFilter() {
            var f = filters();
            for (var k in f) {
                var v = f[k];
                if (Array.isArray(v) ? v.length > 0 : String(v).trim() !== "")
                    return true;
            }
            return false;
        }
        function rangeText(name, lo, hi) {
            if (lo && hi)
                return name + " " + lo + "–" + hi;
            if (lo)
                return name + " ≥ " + lo;
            if (hi)
                return name + " ≤ " + hi;
            return "";
        }
        function summary() {
            var p = [];
            if (fName.text.trim())
                p.push("\u201C" + fName.text.trim() + "\u201D");
            if (fCode.text.trim())
                p.push(fCode.text.trim().toUpperCase());
            if (selectedTypes.length > 0) {
                var labels = selectedTypes.map(code => {
                    var t = typeChoices.find(tc => tc.code === code);
                    return t ? t.label : code;
                });
                p.push(labels.join(", "));
            }
            if (colors.length)
                p.push(colors.map(c => c.charAt(0) + c.slice(1).toLowerCase()).join("/"));
            [rangeText("Lv", fLevel.minText, fLevel.maxText), rangeText("Cost", fCost.minText, fCost.maxText), rangeText("Power", fPower.minText, fPower.maxText), rangeText("Soul", fSoul.minText, fSoul.maxText)].forEach(s => {
                if (s)
                    p.push(s);
            });
            if (fRarity.text.trim())
                p.push(fRarity.text.trim().toUpperCase());
            if (triggerValue())
                p.push("Trigger " + (triggerValue() === "none" ? "none" : triggerValue()));
            if (traitValue())
                p.push("Trait " + traitValue());
            if (fText.text.trim())
                p.push("Text \u201C" + fText.text.trim() + "\u201D");
            return p.join(" · ");
        }
        function recount() {
            matchCount = hasFilter() ? cardDatabase.countAdvanced(filters()) : 0;
        }
        function scheduleRecount() {
            advDebounce.restart();
        }
        function toggleColor(c) {
            var a = colors.slice();
            var i = a.indexOf(c);
            if (i >= 0)
                a.splice(i, 1);
            else
                a.push(c);
            colors = a;
            scheduleRecount();
        }
        function resetAll() {
            fName.text = "";
            fCode.text = "";
            fRarity.text = "";
            fTrigger.currentIndex = 0;
            fTrait.text = "";
            fText.text = "";
            fLevel.minText = "";
            fLevel.maxText = "";
            fCost.minText = "";
            fCost.maxText = "";
            fPower.minText = "";
            fPower.maxText = "";
            fSoul.minText = "";
            fSoul.maxText = "";
            colors = [];
            selectedTypes = [];
            recount();
        }

        onOpened: {
            reloadLists();
            recount();
        }
        Timer {
            id: advDebounce
            interval: 250
            onTriggered: advSearchPopup.recount()
        }

        background: Rectangle {
            radius: 10
            color: Qt.lighter(root.panel, 1.15)
            border.width: 1
            border.color: "#3a3f46"
        }

        contentItem: ColumnLayout {
            spacing: 10

            Label {
                text: "Advanced search"
                color: root.text1
                font.pixelSize: 13
                font.bold: true
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "Only cards matching these filters are compared with this crop. " + "Leave a field empty to ignore it.<br><b>You need to download the set's card data in the 'Card Indexes' tab.</b>"
                color: root.text2
                font.pixelSize: 11
                textFormat: Text.StyledText
            }

            ScrollView {
                id: advScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth

                ColumnLayout {
                    width: advScroll.availableWidth
                    spacing: 8

                    Label {
                        text: "Name"
                        color: root.text2
                        font.pixelSize: 11
                    }
                    FilterField {
                        id: fName
                        placeholderText: "Card name contains…"
                        onTextChanged: advSearchPopup.scheduleRecount()
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Label {
                                text: "Card code"
                                color: root.text2
                                font.pixelSize: 11
                            }
                            FilterField {
                                id: fCode
                                placeholderText: "e.g. WX03 or NIK/S135"
                                onTextChanged: advSearchPopup.scheduleRecount()
                            }
                        }
                        ColumnLayout {
                            Layout.preferredWidth: 110
                            spacing: 4
                            Label {
                                text: "Rarity"
                                color: root.text2
                                font.pixelSize: 11
                            }
                            FilterField {
                                id: fRarity
                                placeholderText: "e.g. SP"
                                onTextChanged: advSearchPopup.scheduleRecount()
                            }
                        }
                    }

                    Label {
                        text: "Card type"
                        color: root.text2
                        font.pixelSize: 11
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Repeater {
                            model: advSearchPopup.typeChoices
                            delegate: Rectangle {
                                id: typeChip
                                required property var modelData
                                readonly property bool on: typeChip.modelData.code === "" ? advSearchPopup.selectedTypes.length === 0 : advSearchPopup.selectedTypes.indexOf(typeChip.modelData.code) >= 0
                                Layout.fillWidth: true
                                Layout.preferredHeight: 28
                                radius: 6
                                color: on ? Qt.rgba(0.29, 0.64, 1, 0.25) : root.panel
                                border.width: 1
                                border.color: on ? root.accent : "#3a3f46"
                                Label {
                                    anchors.centerIn: parent
                                    text: typeChip.modelData.label
                                    color: typeChip.on ? root.text1 : root.text2
                                    font.pixelSize: 11
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        advSearchPopup.toggleCardType(typeChip.modelData.code);
                                    }
                                }
                            }
                        }
                    }

                    Label {
                        text: "Colour"
                        color: root.text2
                        font.pixelSize: 11
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Repeater {
                            model: advSearchPopup.colorChoices
                            delegate: Rectangle {
                                id: colorChip
                                required property var modelData
                                readonly property bool on: advSearchPopup.colors.indexOf(modelData.code) >= 0
                                Layout.fillWidth: true
                                Layout.preferredHeight: 28
                                radius: 6
                                color: on ? Qt.rgba(1, 1, 1, 0.08) : root.panel
                                border.width: 1
                                border.color: on ? colorChip.modelData.swatch : "#3a3f46"
                                Row {
                                    anchors.centerIn: parent
                                    spacing: 5
                                    Rectangle {
                                        width: 9
                                        height: 9
                                        radius: 4.5
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: colorChip.modelData.swatch
                                    }
                                    Label {
                                        text: colorChip.modelData.code.charAt(0) + colorChip.modelData.code.slice(1).toLowerCase()
                                        color: colorChip.on ? root.text1 : root.text2
                                        font.pixelSize: 11
                                    }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: advSearchPopup.toggleColor(colorChip.modelData.code)
                                }
                            }
                        }
                    }

                    Label {
                        text: "Stats"
                        color: root.text2
                        font.pixelSize: 11
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 12
                        rowSpacing: 6
                        RangeRow {
                            id: fLevel
                            label: "Level"
                            Layout.fillWidth: true
                            onEdited: advSearchPopup.scheduleRecount()
                        }
                        RangeRow {
                            id: fCost
                            label: "Cost"
                            Layout.fillWidth: true
                            onEdited: advSearchPopup.scheduleRecount()
                        }
                        RangeRow {
                            id: fPower
                            label: "Power"
                            Layout.fillWidth: true
                            onEdited: advSearchPopup.scheduleRecount()
                        }
                        RangeRow {
                            id: fSoul
                            label: "Soul"
                            Layout.fillWidth: true
                            onEdited: advSearchPopup.scheduleRecount()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 2
                            spacing: 4
                            Label {
                                text: "Trait"
                                color: root.text2
                                font.pixelSize: 11
                            }
                            FilterField {
                                id: fTrait
                                placeholderText: "Any trait"
                                property bool picking: false

                                onPressed: traitSuggest.show()
                                onTextChanged: {
                                    advSearchPopup.scheduleRecount();
                                    if (activeFocus && !picking)
                                        traitSuggest.show();
                                }
                                Keys.onDownPressed: {
                                    traitSuggest.show();
                                    traitListView.forceActiveFocus();
                                }
                                Keys.onEscapePressed: traitSuggest.close()

                                Popup {
                                    id: traitSuggest
                                    y: fTrait.height + 2
                                    width: fTrait.width
                                    padding: 4
                                    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
                                    implicitHeight: Math.min(traitListView.contentHeight + 8, 220)

                                    property var matches: []

                                    function refresh() {
                                        var q = fTrait.text.trim().toLowerCase();
                                        var all = advSearchPopup.traitList;
                                        if (q === "") {
                                            matches = all.slice(0, 300);
                                            return;
                                        }
                                        var starts = [], contains = [];
                                        for (var i = 0; i < all.length; ++i) {
                                            var t = all[i].toLowerCase();
                                            if (t.indexOf(q) === 0)
                                                starts.push(all[i]);
                                            else if (t.indexOf(q) > 0)
                                                contains.push(all[i]);
                                        }
                                        matches = starts.concat(contains).slice(0, 300);
                                    }
                                    function show() {
                                        refresh();
                                        if (matches.length > 0)
                                            open();
                                        else
                                            close();
                                    }
                                    function pick(t) {
                                        fTrait.picking = true;
                                        fTrait.text = t;
                                        fTrait.picking = false;
                                        close();
                                        advSearchPopup.scheduleRecount();
                                    }

                                    background: Rectangle {
                                        radius: 6
                                        color: "#24272c"
                                        border.width: 1
                                        border.color: "#3a3f46"
                                    }
                                    contentItem: ListView {
                                        id: traitListView
                                        clip: true
                                        model: traitSuggest.matches
                                        ScrollIndicator.vertical: ScrollIndicator {}
                                        Keys.onReturnPressed: if (currentIndex >= 0)
                                            traitSuggest.pick(model[currentIndex])
                                        Keys.onEscapePressed: {
                                            traitSuggest.close();
                                            fTrait.forceActiveFocus();
                                        }
                                        delegate: ItemDelegate {
                                            required property string modelData
                                            required property int index
                                            width: traitListView.width
                                            height: 28
                                            highlighted: ListView.isCurrentItem || hovered
                                            contentItem: Text {
                                                text: modelData
                                                color: "#e8eaed"
                                                font.pixelSize: 12
                                                elide: Text.ElideRight
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                            background: Rectangle {
                                                radius: 4
                                                color: highlighted ? "#2c3033" : "transparent"
                                            }
                                            onClicked: traitSuggest.pick(modelData)
                                        }
                                    }
                                }
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            spacing: 4
                            Label {
                                text: "Trigger"
                                color: root.text2
                                font.pixelSize: 11
                            }
                            FilterCombo {
                                id: fTrigger
                                model: advSearchPopup.triggerModel
                                onActivated: advSearchPopup.scheduleRecount()
                            }
                        }
                    }

                    Label {
                        text: "Ability text"
                        color: root.text2
                        font.pixelSize: 11
                    }
                    FilterField {
                        id: fText
                        placeholderText: "Ability text contains…"
                        onTextChanged: advSearchPopup.scheduleRecount()
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                text: !advSearchPopup.hasFilter() ? "Set at least one filter" : (advSearchPopup.matchCount === 0 || advSearchPopup.inIndexCount === 0) ? "No results. Try loosening the filters." : ""
                color: root.warnColor
                font.pixelSize: 11
                elide: Text.ElideRight
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                SmallButton {
                    text: "Reset"
                    onClicked: advSearchPopup.resetAll()
                }
                SmallButton {
                    text: "Cancel"
                    onClicked: advSearchPopup.close()
                }
                SmallButton {
                    primary: true
                    text: "Search"
                    enabled: bridge.currentIndex >= 0 && advSearchPopup.matchCount > 0
                    onClicked: {
                        bridge.searchFiltered(advSearchPopup.filters(), advSearchPopup.summary());
                        advSearchPopup.close();
                    }
                }
            }
        }
    }

    Popup {
        id: quantityPopup
        parent: root.Overlay.overlay || root
        anchors.centerIn: parent
        popupType: Popup.Item
        width: Math.min(280, parent.width - 24)
        height: contentItem.implicitHeight + topPadding + bottomPadding
        padding: 16
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        property int selectionIndex: -1
        property string selectionLabel: ""

        function showForSelection() {
            if (!bridge.isConfirmed || bridge.currentIndex < 0)
                return;
            selectionIndex = bridge.currentIndex;
            selectionLabel = bridge.confirmedText;
            quantityInput.text = String(bridge.quantity);
            open();
        }
        function acceptQuantity() {
            if (!quantityInput.acceptableInput)
                return;
            if (!bridge.isConfirmed || bridge.currentIndex !== selectionIndex || bridge.confirmedText !== selectionLabel) {
                close();
                return;
            }
            bridge.setQuantity(Number(quantityInput.text));
            close();
        }
        onOpened: Qt.callLater(function () {
            if (quantityPopup.visible) {
                quantityInput.forceActiveFocus();
                quantityInput.selectAll();
            }
        })
        Connections {
            target: bridge
            function onStateChanged() {
                if (quantityPopup.visible && (!bridge.isConfirmed || bridge.currentIndex !== quantityPopup.selectionIndex || bridge.confirmedText !== quantityPopup.selectionLabel)) {
                    quantityPopup.close();
                }
            }
        }
        background: Rectangle {
            color: "#242a33"
            radius: 10
            border.color: "#4b586a"
        }
        contentItem: ColumnLayout {
            spacing: 10
            Label {
                text: "Number of copies"
                color: root.text1
                font.pixelSize: 14
                font.bold: true
            }
            TextField {
                id: quantityInput
                Layout.fillWidth: true
                Layout.preferredHeight: 36
                color: root.text1
                font.pixelSize: 16
                horizontalAlignment: Text.AlignHCenter
                selectByMouse: true
                inputMethodHints: Qt.ImhDigitsOnly
                validator: IntValidator {
                    bottom: 1
                    top: 999
                }
                onAccepted: quantityPopup.acceptQuantity()
                background: Rectangle {
                    color: "#1b2028"
                    radius: 6
                    border.color: quantityInput.activeFocus ? root.accent : "#48515e"
                }
            }
            Label {
                text: "1–999 · Enter to confirm · Esc to cancel"
                color: root.text2
                font.pixelSize: 10
            }
            RowLayout {
                Layout.fillWidth: true
                Item {
                    Layout.fillWidth: true
                }
                SmallButton {
                    text: "Cancel"
                    onClicked: quantityPopup.close()
                }
                SmallButton {
                    text: "Apply"
                    primary: true
                    enabled: quantityInput.acceptableInput
                    onClicked: quantityPopup.acceptQuantity()
                }
            }
        }
    }
}
