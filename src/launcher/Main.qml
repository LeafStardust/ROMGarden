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
    property bool hasTouchpad: true
    property bool list: false
    property bool platformOpen: false
    property int highlighted: 0
    function openPlatforms() { highlighted = platform; platformOpen = true }
    function selectPlatform(i) { platformOpen = false; platform = i; update() }
    property bool details: false
    property bool artwork: false
    function back() {
        if (artwork) { artwork = false; choice = Math.max(0,commands.findIndex(item => item[1] === "art")) }
        else dismiss()
    }
    property bool importing: false
    property real exitProgress: 0
    property string removalId: ""
    readonly property bool removing: removalId !== ""
    function dismiss() { removalId = ""; details = false; importing = false }
    property int choice: 0
    property bool managed: !!game && game.source === "Managed"
    property var commands: removing ? [["Cancel","cancel"],["Move to Removed","remove"]] :
        importing ? [["Import ROM","import"],["Apply patch to a base ROM","patched"],["Scan folder","folder"]] :
        managed ? [["Play","play"],["Show active ROM","show"],["Update ROM","update"],["Apply patch","patch"],["Roll back","rollback"],
                   ["Rename","rename"],["Artwork","art"],["Toggle favourite","star"],["Remove from library","askRemove"]]
                   .filter(item => game.platform !== "NDS" || item[1] !== "patch") :
                  [["Play","play"],["Import a managed copy","import"],["Show ROM","show"],["Toggle favourite","star"],["Remove from library","askRemove"]]
    function perform(action, url) {
        if (action === "cancel") { dismiss(); return }
        if (action === "art") { artPanel.begin(game.id); artwork = true; choice = 0; return }
        if (action === "back") { back(); return }
        let id = importing || action === "drop" || !game ? "" : game.id
        if (action === "askRemove") { removalId = id; choice = 0; return }
        if (action === "remove" && (!removing || id !== removalId)) { dismiss(); return }
        dismiss()
        if (action === "star") { star(); return }
        if (action === "play") { sessions.play(id); root.forceActiveFocus(); return }
        if (actions.run(action,id,url || "")) {
            search.clear()
            platform = 0
            choose(0)
        }
        root.forceActiveFocus()
    }
    onDetailsChanged: { choice = 0; if (!details) { removalId = ""; artwork = false } }
    onGameChanged: if (removing && (!game || game.id !== removalId)) dismiss()
    onImportingChanged: choice = 0
    property var systems: ["All platforms", "GB", "GBC", "GBA", "NDS"]
    property var game: grid.currentItem ? grid.currentItem.modelData : null
    function selectId(id) {
        let i = catalog.games.findIndex(row => row.id === id)
        if (i >= 0) {
            grid.currentIndex = i
            grid.positionViewAtIndex(i,GridView.Contain)
        }
    }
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
    property string refreshText: ""
    function rebuild() {
        if (refreshDelay.running) return
        resetRefresh.stop()
        refreshText = "Refreshing…"
        refreshDelay.start()
    }
    Timer {
        id: refreshDelay
        interval: 60
        onTriggered: {
            let id = root.game ? root.game.id : ""
            root.refreshText = catalog.rebuild() ? "Refreshed" : "Refresh failed"
            root.selectId(id)
            resetRefresh.start()
        }
    }
    Timer { id: resetRefresh; interval: 1800; onTriggered: root.refreshText = "" }
    Keys.onPressed: event => {
        if (event.nativeScanCode) controller = false
        if (bin.visible) {
            event.accepted = true
            if (!event.isAutoRepeat || event.key === Qt.Key_Up || event.key === Qt.Key_Down)
                bin.navigate(event.key)
            return
        }
        if (platformOpen) {
            switch (event.key) {
            case Qt.Key_PageUp: case Qt.Key_Up: highlighted = (highlighted+systems.length-1)%systems.length; break
            case Qt.Key_PageDown: case Qt.Key_Down: highlighted = (highlighted+1)%systems.length; break
            case Qt.Key_Return: case Qt.Key_Enter: selectPlatform(highlighted); break
            case Qt.Key_Escape: case Qt.Key_P: platformOpen = false; break
            }
            event.accepted = true
            return
        }
        if (artwork) {
            event.accepted = true
            if (!event.isAutoRepeat) artPanel.navigate(event.key)
            return
        }
        if (details || importing) {
            let count = commands.length + (removing ? 0 : 1)
            switch (event.key) {
            case Qt.Key_Escape: back(); break
            case Qt.Key_Down: choice = (choice+1)%count; break
            case Qt.Key_Up: choice = (choice+count-1)%count; break
            case Qt.Key_Return: case Qt.Key_Enter:
                if (!event.isAutoRepeat) perform(choice === commands.length ? "back" : commands[choice][1])
                break
            case Qt.Key_F: if (details && !removing) star(); break
            }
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
        case Qt.Key_I: importing = true; break
        case Qt.Key_S: if (game && game.available) actions.run("screenshots",game.id,""); break
        case Qt.Key_B: bin.open(); break
        case Qt.Key_V: list = !list; break
        case Qt.Key_F5: rebuild(); break
        case Qt.Key_Q: choose((section+2)%3); break
        case Qt.Key_E: choose((section+1)%3); break
        case Qt.Key_P: openPlatforms(); break
        case Qt.Key_PageUp: selectPlatform((platform+systems.length-1)%systems.length); break
        case Qt.Key_PageDown: selectPlatform((platform+1)%systems.length); break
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
    component PadIcon: Canvas {
        required property string shape
        property color ink: root.quiet
        width: shape === "Touchpad" ? 30 : 22; height: 22
        Accessible.name: shape
        onShapeChanged: requestPaint()
        onInkChanged: requestPaint()
        onPaint: {
            let ctx = getContext("2d")
            ctx.clearRect(0,0,width,height)
            ctx.strokeStyle = ink
            ctx.lineWidth = 2
            ctx.lineCap = "round"
            ctx.lineJoin = "round"
            ctx.beginPath()
            let cx = width/2, cy = height/2
            function line(x,y,u,v) { ctx.moveTo(cx+x,cy+y); ctx.lineTo(cx+u,cy+v) }
            switch (shape) {
            case "Cross":
                line(-7,-7,7,7); line(7,-7,-7,7); break
            case "Circle":
                ctx.arc(cx,cy,7,0,2*Math.PI); break
            case "Touchpad":
                ctx.moveTo(cx-12,cy-7); ctx.lineTo(cx+12,cy-7)
                ctx.lineTo(cx+10,cy+7); ctx.lineTo(cx-10,cy+7); ctx.closePath()
                line(0,-4,0,3); line(-3,0,0,3); line(3,0,0,3); break
            case "Triangle":
                ctx.moveTo(cx,cy-6); ctx.lineTo(cx+7,cy+5); ctx.lineTo(cx-7,cy+5); ctx.closePath(); break
            case "Square":
                ctx.rect(cx-5.5,cy-5.5,11,11); break
            case "Options":
                for (let y of [-5,0,5]) line(-6,y,6,y)
                break
            }
            ctx.stroke()
        }
    }
    component PadHint: Rectangle {
        required property string symbol
        readonly property bool drawn: ["Square","Triangle","Options"].includes(symbol)
        visible: root.controller
        anchors.horizontalCenter: parent.horizontalCenter
        y: -15; z: 3; width: 28; height: 20; radius: 6
        color: "#15272a"; border.color: "#42665e"
        Label {
            anchors.centerIn: parent; color: root.mint
            text: drawn ? "" : symbol
            font.pixelSize: 12
            font.weight: Font.DemiBold
        }
        PadIcon { visible: drawn; anchors.centerIn: parent; shape: symbol; ink: root.mint; height: 18 }
    }
    component Keycap: Rectangle {
        required property string keyName
        height: 24; width: Math.max(24, keyText.implicitWidth + 14)
        radius: 5; color: "#29394e"; border.color: "#556c88"
        Label {
            id: keyText; anchors.centerIn: parent; text: keyName
            font.pixelSize: 14; font.weight: Font.DemiBold
        }
    }
    component Prompt: Row {
        id: prompt
        required property string action
        required property string keys
        property string pad: ""
        spacing: 8; height: 24
        Row {
            visible: !root.controller; spacing: 4
            Repeater {
                model: prompt.keys.split(" ")
                Keycap { required property string modelData; keyName: modelData }
            }
        }
        Item {
            visible: root.controller && (prompt.pad === "vertical" || prompt.pad === "horizontal")
            width: 24; height: 24
            Accessible.name: prompt.pad === "vertical" ? "D-pad up and down" : "D-pad left and right"
            Repeater {
                model: 5
                Rectangle {
                    required property int index
                    width: 7; height: 7; radius: 1
                    x: index === 1 ? 0 : index === 2 ? 16 : 8
                    y: index === 3 ? 0 : index === 4 ? 16 : 8
                    color: index && ((index > 2) === (prompt.pad === "vertical")) ? root.mint : "#52637a"
                }
            }
        }
        PadIcon {
            visible: root.controller && ["Cross","Circle","Touchpad"].includes(prompt.pad)
            shape: prompt.pad; y: 1
        }
        Label {
            visible: root.controller && (prompt.pad === "L1 / R1" || prompt.pad === "RT")
            height: 24; verticalAlignment: Text.AlignVCenter
            text: prompt.pad; color: root.quiet; font.pixelSize: prompt.pad.length === 1 ? 21 : 15
        }
        Label { text: prompt.action; height: 24; verticalAlignment: Text.AlignVCenter; color: root.quiet }
    }
    component Button: Rectangle {
        id: btn
        property string caption
        property string tip: ""
        property string shortcut: ""
        Accessible.role: Accessible.Button
        Accessible.name: caption || tip
        Timer {
            id: delay
            interval: 350
            property bool eligible: area.containsMouse && btn.tip.length > 0 && !area.pressed &&
                !root.controller && !root.details && !root.importing && !root.platformOpen && !bin.visible
            running: eligible
            onEligibleChanged: if (!eligible) hint.visible = false
            onTriggered: hint.visible = true
        }
        Rectangle {
            id: hint
            anchors.right: parent.right; y: parent.height+7
            visible: false; color: "#34465c"; radius: 6
            width: helpText.implicitWidth+22; height: 36; z: 5
            Row {
                id: helpText; anchors.centerIn: parent; spacing: 10
                Keycap { keyName: btn.shortcut; visible: !!btn.shortcut }
                Label { text: btn.tip; font.pixelSize: 14; height: 24; verticalAlignment: Text.AlignVCenter }
            }
        }
        property bool selected: false
        property bool removal: false
        signal clicked()
        signal hovered()
        width: captionText.implicitWidth + 30; height: 36; radius: 8
        color: selected ? (removal ? "#552833" : "#224139") : !root.controller && area.containsMouse ? "#2a384b" : "#1b2533"
        Label {
            id: captionText
            anchors.centerIn: parent
            text: btn.caption; font.weight: Font.DemiBold
            color: btn.selected ? (btn.removal ? "#ffadb1" : root.mint) : "#dce6f2"
        }
        MouseArea {
            id: area
            onPositionChanged: if (!root.controller) btn.hovered()
            onExited: hint.visible = false
            onPressed: hint.visible = false
            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
            onClicked: { root.controller = false; root.forceActiveFocus(); btn.clicked() }
        }
    }
    component ViewButton: Button {
        id: viewButton
        required property bool rows
        width: 40; height: 34; radius: 7
        topLeftRadius: rows ? 0 : 7
        bottomLeftRadius: topLeftRadius
        topRightRadius: rows ? 7 : 0
        bottomRightRadius: topRightRadius
        selected: root.list === rows
        tip: rows ? "List view" : "Grid view"
        onClicked: root.list = rows
        Grid {
            anchors.centerIn: parent
            columns: 2; columnSpacing: 4; rowSpacing: viewButton.rows ? 2 : 4
            Repeater {
                model: viewButton.rows ? 6 : 4
                Rectangle {
                    required property int index
                    width: viewButton.rows ? (index%2 ? 10 : 4) : 7
                    height: viewButton.rows ? 4 : 7
                    radius: 1
                    color: viewButton.selected ? root.mint : "#dce6f2"
                }
            }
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
    Button {
        id: importButton
        tip: "Import"; shortcut: "I"; z: 2
        PadHint { symbol: "L2" }
        x: 238; y: 25; width: 90; selected: true; caption: "Import"
        onClicked: root.importing = true
    }
    Button {
        x: 340; y: 25; width: 40; z: 2
        PadHint { symbol: "R3" }
        enabled: !!root.game && root.game.available
        opacity: enabled ? 1 : 0.45
        tip: "Open screenshots"; shortcut: "S"
        onClicked: actions.run("screenshots",root.game.id,"")
        Rectangle {
            anchors.centerIn: parent; anchors.verticalCenterOffset: 1; width: 22; height: 16; radius: 3
            color: "transparent"; border.width: 2; border.color: "#dce6f2"
            Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: -2; width: 10; height: 4; radius: 1; color: "#dce6f2" }
            Rectangle { anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: "transparent"; border.width: 2; border.color: "#dce6f2" }
        }
    }
    Rectangle {
        x: parent.width-width-280; y: 24; width: Math.min(260,parent.width-702); height: 38
        radius: 8; color: "#1b2533"; border.color: search.activeFocus ? root.mint : "#304055"
        Label { x: 14; anchors.verticalCenter: parent.verticalCenter; color: root.quiet
            visible: !search.text && !search.activeFocus; text: "Search games" }
        Label { anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter
            visible: !search.text && !search.activeFocus; text: "/" }
        TextInput {
            id: search
            anchors.fill: parent; anchors.margins: 10; color: "white"; clip: true
            font.pixelSize: 15; selectByMouse: true
            onTextChanged: root.update()
            onAccepted: root.forceActiveFocus()
            Keys.onEscapePressed: { clear(); root.forceActiveFocus() }
        }
    }
    Button {
        id: binButton
        PadHint { symbol: "L3" }
        anchors.right: refreshButton.left; anchors.rightMargin: 12
        y: 25; z: 2; width: 40
        tip: "Recycle Bin"; shortcut: "B"
        onClicked: bin.open()
        Item {
            anchors.centerIn: parent; width: 18; height: 20
            Rectangle { x: 6; width: 6; height: 3; color: root.mint; radius: 1 }
            Rectangle { y: 3; width: 18; height: 2; color: root.mint; radius: 1 }
            Rectangle {
                x: 2; y: 6; width: 14; height: 14; radius: 2
                color: "transparent"; border.color: root.mint; border.width: 2
                Rectangle { x: 5; y: 3; width: 1; height: 8; color: root.mint }
                Rectangle { x: 8; y: 3; width: 1; height: 8; color: root.mint }
            }
        }
    }
    Button {
        id: refreshButton
        PadHint { symbol: "Options" }
        x: parent.width-width-32; y: 25; z: 2
        width: 130
        caption: root.refreshText || "Refresh library"
        selected: root.refreshText !== ""
        tip: "Rescan local games and artwork"; shortcut: "F5"
        onClicked: root.rebuild()
    }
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
        id: tools
        anchors.right: parent.right; anchors.rightMargin: 32; y: 112; spacing: 6; z: 1
        Button {
            id: platformButton
            PadHint { symbol: "Square" }
            tip: "Filter by platform"; shortcut: "P"
            width: 158; caption: root.systems[root.platform] + "     "
            selected: root.platformOpen || root.platform !== 0
            Label {
                anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter
                text: root.platformOpen ? "▴" : "▾"; color: root.mint
            }
            onClicked: root.openPlatforms()
        }
        Rectangle {
            width: 82; height: 36; radius: 8; color: "#40516a"
            Row {
                x: 1; y: 1
                ViewButton { rows: false }
                ViewButton { rows: true }
            }
            Rectangle { x: 40; y: 1; width: 1; height: 34; color: "#40516a" }
            PadHint { symbol: "Triangle" }
        }
    }
    Item {
        visible: root.platformOpen; anchors.fill: parent; z: 4
        MouseArea { anchors.fill: parent; onClicked: root.platformOpen = false }
        Rectangle {
            x: tools.x+platformButton.x; y: tools.y+42; width: 158; height: options.height+12
            radius: 10; color: "#1b2533"; border.color: "#40516a"
            Column {
                id: options
                x: 6; y: 6
                Repeater {
                    model: root.systems
                    Rectangle {
                        id: option
                        required property int index
                        required property string modelData
                        width: 146; height: 36; radius: 6
                        color: root.highlighted === index ? "#30465a" : "transparent"
                        Label { x: 10; anchors.verticalCenter: parent.verticalCenter; text: option.modelData }
                        Label { x: 120; anchors.verticalCenter: parent.verticalCenter; text: "✓"; color: root.mint; visible: root.platform === option.index }
                        MouseArea {
                            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                            onPositionChanged: if (!root.controller) root.highlighted = option.index
                            onClicked: root.selectPlatform(option.index)
                        }
                    }
                }
            }
        }
    }
    GridView {
        id: grid
        objectName: "libraryGrid"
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
                        visible: cover.status !== Image.Ready && customIcon.status !== Image.Ready
                    }
                    Label { x: 14; y: 8; text: "✦"; color: "#bac8e0"; visible: !root.list && cover.status !== Image.Ready }
                    Label { x: parent.width-34; y: parent.height-40; text: "✧"; color: "#bac8e0"; visible: !root.list && cover.status !== Image.Ready }
                    Image {
                        id: cover
                        anchors.fill: parent; fillMode: Image.PreserveAspectFit
                        source: root.list ? "" : card.modelData.cover; asynchronous: true; cache: false
                        sourceSize: Qt.size(512,512)
                        visible: !root.list
                    }
                    Image {
                        id: customIcon
                        anchors.centerIn: parent; width: root.list ? 44 : 104; height: width
                        fillMode: Image.PreserveAspectFit; sourceSize: Qt.size(208,208)
                        source: root.list ? card.modelData.icon : ""
                        visible: root.list
                        asynchronous: true; cache: false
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
                Item {
                    objectName: "favouriteButton"
                    width: 36; height: 36
                    anchors.right: parent.right; anchors.rightMargin: 8
                    y: root.list ? (parent.height-height)/2 : 164
                    Rectangle {
                        anchors.centerIn: parent
                        width: 26; height: 26; radius: 6
                        visible: starArea.containsMouse
                        color: starArea.pressed ? "#59482d" : "#393630"
                        border.color: "#ffdb8c"
                    }
                    Canvas {
                        anchors.centerIn: parent
                        width: 20; height: 20
                        property bool filled: card.modelData.starred
                        property color ink: filled || starArea.containsMouse ? "#ffdb8c" : root.quiet
                        onFilledChanged: requestPaint()
                        onInkChanged: requestPaint()
                        onPaint: {
                            const ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.beginPath()
                            ctx.moveTo(10, 2)
                            ctx.lineTo(12.5, 7.5)
                            ctx.lineTo(18.5, 8)
                            ctx.lineTo(14, 12)
                            ctx.lineTo(15.25, 18)
                            ctx.lineTo(10, 15)
                            ctx.lineTo(4.75, 18)
                            ctx.lineTo(6, 12)
                            ctx.lineTo(1.5, 8)
                            ctx.lineTo(7.5, 7.5)
                            ctx.closePath()
                            ctx.lineJoin = "round"
                            ctx.lineWidth = 1.5
                            ctx.strokeStyle = ink
                            ctx.stroke()
                            if (filled) { ctx.fillStyle = ink; ctx.fill() }
                        }
                    }
                    MouseArea {
                        id: starArea
                        anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                        onClicked: { root.forceActiveFocus(); grid.currentIndex = card.index; root.star() }
                    }
                }
            }
        }
        Label {
            anchors.centerIn: parent; visible: !grid.count
            text: search.text || root.platform ? "No matching games" : root.section === 1 ? "Star a game to add it here" :
                root.section === 2 ? "No recent games" : "Choose Import or drop a ROM, patch or folder here."
            color: root.quiet
        }
    }
    Label { x: 32; y: parent.height-48; text: catalog.status; color: root.mint; width: Math.max(0, prompts.x-48) }
    Row {
        id: prompts
        visible: root.exitProgress === 0
        anchors.right: parent.right; anchors.rightMargin: 32; y: parent.height-48
        spacing: 26
        Row {
            visible: root.platformOpen; spacing: 26
            Prompt { keys: "↑ ↓"; pad: "vertical"; action: "Choose" }
            Prompt { keys: "Enter"; pad: "Cross"; action: "Apply" }
            Prompt { keys: "Esc"; pad: "Circle"; action: "Cancel" }
        }
        Prompt { visible: !root.platformOpen; keys: "Q E"; pad: "L1 / R1"; action: "Tabs" }
        Row {
            visible: !root.controller && !root.platformOpen; spacing: 26
            Prompt { keys: "P"; action: "Platform" }
            Prompt { keys: "F"; action: "Favourite" }
        }
        Row {
            visible: root.controller && !root.platformOpen
            spacing: 8
            Item {
                width: 20; height: 24
                Accessible.name: "Create"
                Repeater {
                    model: 3
                    Rectangle {
                        required property int index
                        x: 9; y: 2; width: 2; height: 9; radius: 1
                        color: root.quiet
                        transform: Rotation { origin.x: 1; origin.y: 13; angle: (index-1)*40 }
                    }
                }
                HoverHandler { id: createHover }
                Rectangle {
                    visible: createHover.hovered && !bin.visible && !root.details && !root.importing
                    anchors.bottom: parent.top; anchors.bottomMargin: 6
                    anchors.horizontalCenter: parent.horizontalCenter
                    color: "#34465c"; radius: 6; width: 174; height: 32
                    Row {
                        anchors.centerIn: parent; spacing: 8
                        Keycap { keyName: "F" }
                        Label { text: "Favourite"; height: 24; verticalAlignment: Text.AlignVCenter }
                    }
                }
            }
            Label { text: "Favourite"; height: 24; verticalAlignment: Text.AlignVCenter; color: root.quiet }
        }
        Prompt { visible: !root.platformOpen; keys: "Enter"; pad: "Cross"; action: "Details" }
        Prompt {
            visible: root.controller && !root.platformOpen
            keys: ""; pad: root.hasTouchpad ? "Touchpad" : "RT"; action: "(Hold) Exit"
        }
    }
    Rectangle {
        z: 8
        visible: root.exitProgress > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom; anchors.bottomMargin: 18
        width: 264; height: 64; radius: 12
        color: "#10151f"; border.color: "#40516a"
        Canvas {
            id: exitRing
            x: 14; y: 10; width: 44; height: 44
            property real progress: root.exitProgress
            onProgressChanged: requestPaint()
            onPaint: {
                let ctx = getContext("2d")
                ctx.clearRect(0,0,width,height)
                ctx.lineWidth = 4
                ctx.lineCap = "round"
                ctx.beginPath()
                ctx.arc(22,22,18,0,2*Math.PI)
                ctx.strokeStyle = "#34465c"
                ctx.stroke()
                ctx.beginPath()
                ctx.arc(22,22,18,-Math.PI/2,2*Math.PI*progress-Math.PI/2)
                ctx.strokeStyle = root.mint
                ctx.stroke()
            }
        }
        Row {
            x: 70; y: 8; spacing: 8
            PadIcon { visible: root.hasTouchpad; shape: "Touchpad"; ink: "#f1f5f9" }
            Label { text: (root.hasTouchpad ? "" : "RT ") + "(Hold) Exit"; height: 22; verticalAlignment: Text.AlignVCenter; font.weight: Font.DemiBold }
        }
        Label { x: 70; y: 34; text: "Release to cancel"; color: root.quiet; font.pixelSize: 13 }
    }
    DropArea {
        anchors.fill: parent
        enabled: !root.details && !root.importing && !root.platformOpen && !bin.visible
        onDropped: drop => {
            if (drop.hasUrls && drop.urls.length === 1) {
                let file = drop.urls[0]
                drop.acceptProposedAction()
                Qt.callLater(function() { root.perform("drop", file) })
            }
        }
    }
    Rectangle {
        id: bin
        objectName: "recycleBin"
        anchors.fill: parent; z: 6; visible: false; color: "#bb080c14"
        property var dataSet: ({})
        property string note: ""
        property string pending: ""
        property int actionIndex: 0
        property var entry: (dataSet.rows || [])[entries.currentIndex]
        readonly property var buttons: pending ? ["Cancel",pending === "empty" ? "Empty bin" : "Delete permanently"] :
            entry ? ["Restore","Delete permanently","Empty bin","Close"] : ["Close"]
        function open() {
            root.forceActiveFocus()
            pending = ""
            note = ""
            actionIndex = 0
            dataSet = actions.recycleBin()
            entries.currentIndex = entries.count ? 0 : -1
            visible = true
        }
        function back() {
            if (pending) { pending = ""; actionIndex = 0 }
            else visible = false
        }
        function act(index) {
            if (pending && index === 0) { back(); return }
            if (!pending && index === buttons.length-1) { back(); return }
            if (!entry) return
            if (!pending && index !== 0) {
                pending = index === 1 ? "delete" : "empty"
                actionIndex = 0
                return
            }
            let operation = pending || "restore"
            let result = actions.changeBin(operation,entry.slot)
            open()
            note = result || (operation === "restore" ? "Game restored" :
                              operation === "empty" ? "Listed games deleted" : "Game deleted")
        }
        function navigate(key) {
            if (key === Qt.Key_Escape) back()
            else if (key === Qt.Key_Left) actionIndex = (actionIndex+buttons.length-1)%buttons.length
            else if (key === Qt.Key_Right) actionIndex = (actionIndex+1)%buttons.length
            else if (key === Qt.Key_Enter || key === Qt.Key_Return) act(actionIndex)
            else if (!pending && (key === Qt.Key_Up || key === Qt.Key_Down) && entries.count) {
                entries.currentIndex = (entries.currentIndex+entries.count+(key === Qt.Key_Up ? -1 : 1))%entries.count
                actionIndex = 0
            }
        }
        MouseArea { anchors.fill: parent; onClicked: bin.back() }
        Rectangle {
            anchors.centerIn: parent; width: 660; height: bin.pending ? 276 : Math.min(510,root.height-40)
            color: "#1b2533"; radius: 14; border.color: "#34465c"
            MouseArea { anchors.fill: parent }
            Label {
                x: 26; y: 20; font.pixelSize: 22; font.weight: Font.DemiBold
                text: bin.pending === "empty" ? "Empty Recycle Bin?" : bin.pending ? "Delete permanently?" : "Recycle Bin"
            }
            Label {
                anchors.right: parent.right; anchors.rightMargin: 26; y: 26; color: root.mint
                text: bin.pending === "delete" && bin.entry ? bin.entry.size :
                    entries.count+(entries.count === 1 ? " game" : " games")+"   /   "+(bin.dataSet.size || "0 B")
            }
            Label {
                x: 26; y: 62; width: 608; color: root.quiet
                text: bin.pending === "empty" ? "All listed games" : bin.pending && bin.entry ? bin.entry.title :
                    bin.dataSet.error || (bin.dataSet.skipped ? bin.dataSet.skipped+" unverified entries excluded. Check Removed." : "")
            }
            Row {
                visible: !bin.pending && !bin.dataSet.error && !bin.dataSet.skipped
                x: 26; y: 60; spacing: 32
                Prompt { keys: "↑ ↓"; pad: "vertical"; action: "Game" }
                Prompt { keys: "← →"; pad: "horizontal"; action: "Action" }
                Prompt { keys: "Enter"; pad: "Cross"; action: "Select" }
                Prompt { keys: "Esc"; pad: "Circle"; action: "Back" }
            }
            Label {
                visible: !!bin.pending; x: 26; y: 102; width: 608; height: 90; wrapMode: Text.WordWrap
                color: "#ffc690"
                text: (bin.pending === "empty" ? "All listed ROMs and managed folders, including their saves, states and backups, will be deleted. Loose-game progress stays in Data." :
                    bin.entry && bin.entry.managed ? "The entire managed folder will be deleted, including all ROM versions, saves, states and backups. The original import source stays in place." :
                    "This ROM file will be deleted. Saves and states stay in Data.") + " This cannot be undone."
            }
            ListView {
                id: entries
                visible: !bin.pending
                x: 24; y: 98; width: 612; height: parent.height-210; clip: true
                model: bin.dataSet.rows || []
                spacing: 4
                delegate: Rectangle {
                    required property int index
                    required property var modelData
                    width: 612; height: 58; radius: 7
                    color: ListView.isCurrentItem ? "#224139" : "#151e2b"
                    Label { x: 14; y: 7; width: 450; text: modelData.title; textFormat: Text.PlainText }
                    Label { x: 14; y: 30; color: root.quiet; font.pixelSize: 13
                        text: (modelData.managed ? "Managed folder" : "Loose ROM")+"   /   "+modelData.slot.slice(0,8) }
                    Label { anchors.right: parent.right; anchors.rightMargin: 16; y: 18; text: modelData.size; color: root.mint }
                    MouseArea { anchors.fill: parent; onClicked: { entries.currentIndex = index; bin.actionIndex = 0 } }
                }
                Label { anchors.centerIn: parent; visible: !entries.count
                    text: bin.dataSet.skipped || bin.dataSet.error ? "No verified games" : "Recycle Bin is empty" }
            }
            Label { x: 26; y: parent.height-108; width: 608; height: 44; wrapMode: Text.WordWrap
                visible: !bin.pending; color: root.mint; text: bin.note; textFormat: Text.PlainText }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter; y: parent.height-58; spacing: 10
                Repeater {
                    model: bin.buttons
                    Button {
                        required property int index
                        required property string modelData
                        caption: modelData; selected: bin.actionIndex === index
                        onHovered: if (!bin.pending) bin.actionIndex = index
                        onClicked: bin.act(index)
                    }
                }
            }
        }
    }
    Rectangle {
        z: 5
        visible: root.importing || (root.details && !!root.game)
        anchors.fill: parent; color: "#bb080c14"
        MouseArea { anchors.fill: parent; onClicked: root.artwork ? artPanel.back() : root.dismiss() }
        Rectangle {
            visible: !root.artwork
            readonly property int step: root.commands.length > 8 && root.height < 600 ? 37 : 42
            anchors.centerIn: parent; width: 520; height: (root.removing ? 156 : 194) + step*root.commands.length
            radius: 14; color: "#1b2533"; border.color: "#34465c"
            MouseArea { anchors.fill: parent }
            Label {
                x: 28; y: 20; color: root.mint
                text: root.removing ? "REMOVE FROM LIBRARY?" : root.importing ? "ROMGARDEN   /   LIBRARY" : root.game ? root.game.platform + "   /   " + root.game.source : ""
            }
            Label {
                x: 28; y: 50; width: 464; font.pixelSize: 21; font.weight: Font.DemiBold
                text: root.importing ? "Add a game" : root.game ? root.game.title : ""
            }
            Label {
                x: 28; y: 86; width: 464; color: root.quiet
                text: root.removing ? (root.managed ? "Move the game folder, saves and backups to Removed." : "Move this ROM to Removed. Saves stay in Data.") :
                      root.importing ? "Import a copy. Your original files stay where they are." :
                      root.game && root.game.available ? "Play starts the game with your last selected profile." : "ROM file missing"
            }
            Column {
                objectName: "menuRows"
                x: 28; y: 124; spacing: parent.step - 36
                Repeater {
                    model: root.commands
                    Button {
                        required property int index
                        required property var modelData
                        width: 464; selected: root.choice === index
                        removal: modelData[1] === "askRemove" || modelData[1] === "remove"
                        onHovered: root.choice = index
                        caption: modelData[1] === "star" ? (root.game && root.game.starred ? "Remove favourite" : "Add favourite") : modelData[0]
                        onClicked: root.perform(modelData[1])
                    }
                }
            }
            Button {
                x: 28; y: parent.height-54; width: 464; caption: "Close"
                visible: !root.removing
                selected: root.choice === root.commands.length
                onHovered: root.choice = root.commands.length
                onClicked: root.back()
            }
        }
        Rectangle {
            id: artPanel
            objectName: "artPanel"
            visible: root.artwork
            anchors.centerIn: parent
            width: 560; height: 438; radius: 14
            color: "#1b2533"; border.color: "#34465c"
            property string gameId: ""
            property int tile: 0
            property int option: 0
            property int stage: 0 // previews, actions, reset confirmation
            readonly property bool icon: tile === 1
            readonly property string kind: icon ? "icon" : "cover"
            readonly property bool custom: !!root.game && !!root.game[kind].toString()
            readonly property var choices: stage === 2 ? ["Cancel","Use default"] :
                custom ? ["Change "+kind,"Use default","Back"] : ["Change "+kind,"Back"]
            function begin(id) {
                gameId = id
                tile = 0
                stage = option = 0
            }
            function back() {
                if (stage) { stage--; option = 0 }
                else root.back()
            }
            function activate(index) {
                if (!root.game || root.game.id !== gameId) { root.dismiss(); return }
                if (!stage) {
                    if (index === 2) { back(); return }
                    tile = index
                    option = 0
                    stage = 1
                    return
                }
                if (stage === 1 && index === choices.length-1 || stage === 2 && index === 0) {
                    back()
                    return
                }
                if (stage === 1 && index === 1) { stage = 2; option = 0; return }
                let action = stage === 2 ? (icon ? "clearIcon" : "clearCover") : kind
                if (actions.run(action,gameId,"")) {
                    root.selectId(gameId)
                    stage = 0
                } else stage = 1
                option = 0
                root.forceActiveFocus()
            }
            function navigate(key) {
                if (key === Qt.Key_Escape) back()
                else if (key === Qt.Key_Return || key === Qt.Key_Enter) activate(stage ? option : tile)
                else if (stage) {
                    if (key === Qt.Key_Up) option = (option+choices.length-1)%choices.length
                    if (key === Qt.Key_Down) option = (option+1)%choices.length
                } else if (key === Qt.Key_Left || key === Qt.Key_Right) tile = key === Qt.Key_Left ? 0 : 1
                else if (key === Qt.Key_Down) tile = 2
                else if (key === Qt.Key_Up && tile === 2) tile = 0
            }
            MouseArea { anchors.fill: parent }
            Label { x: 26; y: 20; color: root.mint; text: "ARTWORK" }
            Label {
                x: 26; y: 46; width: 508; font.pixelSize: 22; font.weight: Font.DemiBold
                text: root.game ? root.game.title : ""
            }
            Row {
                x: 26; y: 90; spacing: 16
                Repeater {
                    model: root.artwork ? ["Cover","Icon"] : []
                    Rectangle {
                        id: artTile
                        required property int index
                        required property string modelData
                        readonly property url own: !root.game ? "" : index ? root.game.icon : root.game.cover
                        width: 246; height: 264; radius: 10
                        color: "#10151f"; border.width: 2
                        border.color: artPanel.tile === index ? root.mint : "#34465c"
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData
                        Item {
                            x: 14; y: 14; width: 218; height: 185
                            Image {
                                id: primaryArt
                                anchors.fill: parent; fillMode: Image.PreserveAspectFit
                                sourceSize: Qt.size(436,370); cache: false; source: artTile.own
                            }
                            Sprout {
                                anchors.centerIn: parent; width: 84; height: 84
                                visible: primaryArt.status !== Image.Ready
                            }
                        }
                        Label { anchors.horizontalCenter: parent.horizontalCenter; y: 207
                            text: artTile.modelData; font.pixelSize: 18; font.weight: Font.DemiBold }
                        Label { anchors.horizontalCenter: parent.horizontalCenter; y: 235; color: root.quiet
                            text: primaryArt.status === Image.Ready ? "Custom" : "Default · Sprout" }
                        MouseArea {
                            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                            enabled: artPanel.stage === 0
                            onPositionChanged: if (!root.controller) artPanel.tile = artTile.index
                            onClicked: { root.controller = false; artPanel.activate(artTile.index) }
                        }
                    }
                }
            }
            Button {
                x: 26; y: 378; width: 508; caption: "Back"
                enabled: artPanel.stage === 0
                selected: artPanel.tile === 2
                onHovered: artPanel.tile = 2
                onClicked: artPanel.back()
            }
            Rectangle {
                visible: artPanel.stage > 0
                anchors.fill: parent; radius: 14; color: "#ce080c14"
                MouseArea { anchors.fill: parent; onClicked: artPanel.back() }
                Rectangle {
                    width: 396; height: 118 + artPanel.choices.length*44; radius: 12
                    color: "#1b2533"; border.color: "#40516a"; anchors.centerIn: parent
                    MouseArea { anchors.fill: parent }
                    Label {
                        x: 20; y: 18; font.pixelSize: 19; font.weight: Font.DemiBold
                        text: artPanel.stage === 2 ? "Use default "+artPanel.kind+"?" : artPanel.icon ? "Icon" : "Cover"
                    }
                    Label {
                        x: 20; y: 48; width: 356; height: 46; color: root.quiet; wrapMode: Text.WordWrap
                        text: artPanel.stage === 2 ? "Remove the custom "+artPanel.kind+" from this game? Your image file will be kept." :
                            artPanel.icon ? "Shown in list view, the Player and new shortcuts." : "Shown on the game card in grid view."
                    }
                    Column {
                        x: 20; y: 98; spacing: 8
                        Repeater {
                            model: artPanel.choices
                            Button {
                                required property int index
                                required property string modelData
                                width: 356; caption: modelData
                                selected: artPanel.option === index
                                removal: artPanel.stage === 2 && index === 1
                                onHovered: if (artPanel.stage === 1) artPanel.option = index
                                onClicked: artPanel.activate(index)
                            }
                        }
                    }
                }
            }
        }
    }
}
