import QtQuick

Rectangle {
    id: root
    width: 1120; height: 720
    color: "#10151f"
    focus: true
    readonly property color mint: "#85e0b2"
    readonly property color quiet: "#a5b4c9"
    property int section: 0
    property int platform: 0
    property bool controller: false
    property bool list: false
    property bool details: false
    property var systems: ["All platforms", "GB", "GBC", "GBA"]
    property var game: grid.currentItem ? grid.currentItem.modelData : null
    function update() {
        if (!grid) return
        details = false
        catalog.filter(search.text, platform ? systems[platform] : "", section)
        grid.currentIndex = grid.count ? 0 : -1
    }
    function choose(i) { section = i; update() }
    function star() {
        if (!game) return
        let i = grid.currentIndex
        catalog.favourite(game.id)
        grid.currentIndex = Math.min(grid.count - 1, i)
        details = false
    }
    function rebuild() { catalog.rebuild(); update() }
    Keys.onPressed: event => {
        if (event.nativeScanCode) controller = false
        if (details && ![Qt.Key_Escape,Qt.Key_Return,Qt.Key_Enter,Qt.Key_F].includes(event.key)) {
            event.accepted = true
            return
        }
        switch (event.key) {
        case Qt.Key_Escape:
            if (details) details = false
            else { search.clear(); platform = 0; choose(0) }
            break
        case Qt.Key_Return: case Qt.Key_Enter: if (game) details = !details; break
        case Qt.Key_F: star(); break
        case Qt.Key_V: list = !list; break
        case Qt.Key_F5: rebuild(); break
        case Qt.Key_Q: choose((section+2)%3); break
        case Qt.Key_E: choose((section+1)%3); break
        case Qt.Key_P: platform = (platform+1)%4; update(); break
        case Qt.Key_Slash: search.forceActiveFocus(); break
        case Qt.Key_Down: grid.moveCurrentIndexDown(); break
        case Qt.Key_Up: grid.moveCurrentIndexUp(); break
        case Qt.Key_Right: grid.moveCurrentIndexRight(); break
        case Qt.Key_Left: grid.moveCurrentIndexLeft(); break
        default: return
        }
        event.accepted = true
    }
    component Label: Text {
        color: "#f1f5f9"
        font.family: "Segoe UI"
        font.pixelSize: 15
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }
    component Button: Rectangle {
        id: btn
        property string caption
        property bool selected: false
        signal clicked()
        width: captionText.implicitWidth + 30; height: 36; radius: 8
        color: selected ? "#224139" : area.containsMouse ? "#2a384b" : "#1b2533"
        Label {
            id: captionText
            anchors.centerIn: parent
            text: btn.caption; font.weight: Font.DemiBold
            color: btn.selected ? root.mint : "#dce6f2"
        }
        MouseArea {
            id: area
            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
            onClicked: { root.controller = false; root.forceActiveFocus(); btn.clicked() }
        }
    }
    component Sprout: Item {
        property color tint: root.mint
        implicitWidth: 36; implicitHeight: 36
        Repeater {
            model: ["        ###","       ####","      #### ","###   ##   ","##### #    "," ######    ","    ##     ","    ##     ","  ######   "]
            delegate: Row {
                id: leaves
                required property int index
                required property string modelData
                y: (index+1)*parent.width/11
                Repeater {
                    model: leaves.modelData.split("")
                    Rectangle {
                        required property string modelData
                        width: leaves.parent.width/11; height: width
                        color: modelData === "#" ? leaves.parent.tint : "transparent"
                    }
                }
            }
        }
    }
    Row {
        x: 30; y: 24; spacing: 10
        Sprout {}
        Label { text: "ROMGarden"; font.pixelSize: 24; font.weight: Font.DemiBold }
    }
    Rectangle {
        x: parent.width-width-200; y: 24; width: 260; height: 38
        radius: 8; color: "#1b2533"; border.color: search.activeFocus ? root.mint : "#304055"
        Label { x: 14; anchors.verticalCenter: parent.verticalCenter; color: root.quiet
            visible: !search.text && !search.activeFocus; text: "Search games                         /" }
        TextInput {
            id: search
            anchors.fill: parent; anchors.margins: 10; color: "white"; clip: true
            font.pixelSize: 15; selectByMouse: true
            onTextChanged: root.update()
            onAccepted: root.forceActiveFocus()
            Keys.onEscapePressed: { clear(); root.forceActiveFocus() }
        }
    }
    Button { x: parent.width-width-32; y: 25; caption: "Rebuild index"; onClicked: root.rebuild() }
    Rectangle { y: 86; width: parent.width; height: 1; color: "#273244" }
    Row {
        x: 32; y: 112; spacing: 8
        Repeater {
            model: ["All games", "Favourites", "Recently played"]
            Button {
                required property int index
                required property string modelData
                caption: modelData; selected: root.section === index
                onClicked: root.choose(index)
            }
        }
    }
    Row {
        anchors.right: parent.right; anchors.rightMargin: 32; y: 112; spacing: 8
        Button { caption: root.systems[root.platform] + "   ›"; onClicked: { root.platform = (root.platform+1)%4; root.update() } }
        Button { caption: root.list ? "Grid view" : "List view"; onClicked: root.list = !root.list }
    }
    GridView {
        id: grid
        x: 24; y: 168; width: parent.width-48; height: parent.height-242
        clip: true; boundsBehavior: Flickable.StopAtBounds
        cellWidth: root.list ? width : Math.floor(width / Math.max(1,Math.floor(width/205)))
        cellHeight: root.list ? 76 : 246
        model: catalog.games
        delegate: Item {
            id: card
            required property var modelData
            required property int index
            width: grid.cellWidth; height: grid.cellHeight
            Rectangle {
                id: tile
                anchors.fill: parent; anchors.margins: 8; radius: 12
                color: "#1b2533"
                border.width: 2
                border.color: card.GridView.isCurrentItem ? root.mint : hover.containsMouse ? "#637e98" : "transparent"
                Rectangle {
                    id: art
                    x: 6; y: 6; width: root.list ? 52 : parent.width-12; height: root.list ? 48 : 154
                    radius: 8
                    color: card.modelData.platform === "GBA" ? "#343156" : card.modelData.platform === "GBC" ? "#23433f" : "#344052"
                    Sprout {
                        anchors.centerIn: parent; width: root.list ? 33 : 77; height: width
                        tint: card.modelData.platform === "GBA" ? "#c6baff" : card.modelData.platform === "GB" ? "#ccdbf0" : root.mint
                        visible: cover.status !== Image.Ready
                    }
                    Label { x: 14; y: 8; text: "✦"; color: "#bac8e0"; visible: !root.list }
                    Label { x: parent.width-34; y: parent.height-40; text: "✧"; color: "#bac8e0"; visible: !root.list }
                    Image {
                        id: cover
                        anchors.fill: parent; fillMode: Image.PreserveAspectFit
                        source: card.modelData.cover; asynchronous: true; sourceSize.width: 512
                    }
                }
                Label {
                    x: root.list ? 76 : 16; y: root.list ? 7 : 170; width: parent.width-x-44
                    text: card.modelData.title; font.pixelSize: 17; font.weight: Font.DemiBold
                }
                Label {
                    x: root.list ? 76 : 16; y: root.list ? 32 : 198; color: root.quiet
                    width: parent.width-x-20; font.pixelSize: 13
                    text: card.modelData.platform + "   ·   " + (!card.modelData.available ? "Missing ROM" : card.modelData.played || card.modelData.source)
                }
                MouseArea {
                    id: hover
                    anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                    onClicked: { root.forceActiveFocus(); grid.currentIndex = card.index; root.details = true }
                }
                Label {
                    x: parent.width-38; y: root.list ? 10 : 164
                    text: card.modelData.starred ? "★" : "☆"; font.pixelSize: 24
                    color: card.modelData.starred ? "#ffdb8c" : root.quiet
                    MouseArea {
                        anchors.fill: parent; anchors.margins: -5; cursorShape: Qt.PointingHandCursor
                        onClicked: { root.forceActiveFocus(); grid.currentIndex = card.index; root.star() }
                    }
                }
            }
        }
        Label {
            anchors.centerIn: parent; visible: !grid.count
            text: search.text || root.platform ? "No matching games" : root.section === 1 ? "Star a game to add it here" :
                root.section === 2 ? "No recent games" : "Place .gb, .gbc or .gba files beside ROMGarden.exe, then rebuild the index."
            color: root.quiet
        }
    }
    Label { x: 32; y: parent.height-48; text: catalog.status; color: root.mint; width: parent.width-495 }
    Label {
        anchors.right: parent.right; anchors.rightMargin: 32; y: parent.height-48
        color: root.quiet; text: root.controller ? "L1 / R1   Tabs      □   Favourite      △   View      ×   Details" : "Q / E   Tabs      P   Platform      F   Favourite      Enter   Details"
    }
    Rectangle {
        visible: root.details && !!root.game
        anchors.fill: parent; color: "#bb080c14"
        MouseArea { anchors.fill: parent; onClicked: root.details = false }
        Rectangle {
            anchors.centerIn: parent; width: 520; height: 250; radius: 14; color: "#1b2533"
            MouseArea { anchors.fill: parent }
            Label { x: 28; y: 24; color: root.mint; text: root.game ? root.game.platform + "   /   " + root.game.source : "" }
            Label { x: 28; y: 58; width: 464; font.pixelSize: 21; maximumLineCount: 2; wrapMode: Text.Wrap; text: root.game ? root.game.title : "" }
            Label { x: 28; y: 130; color: root.quiet; text: root.game && root.game.available ? "Open the ROM with ROMGarden.Player.exe to play." : "ROM file missing" }
            Button { x: 28; y: 188; caption: root.game && root.game.starred ? "Remove favourite" : "Add favourite"; onClicked: root.star() }
            Button { x: 400; y: 188; caption: "Close"; onClicked: root.details = false }
        }
    }
}
