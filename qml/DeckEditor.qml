import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Dialogs

Item {
    id: editor
    signal back()
    signal saved(string id)
    signal deleted()

    property string profileId: ""
    property string artworkPath: ""
    property string artworkUrl: ""
    property var trackers: []
    property var colors: []
    property var customTrackers: []
    property var customEmblems: []
    property var startingValues: ({})
    readonly property var startingRows: {
        var rows = [{id:"life", label:"Life"},
                    {id:"commander_damage", label:"Commander damage per opponent"}]
        var all = basicTrackers.concat(mechanicTrackers, statusTrackers, extraTrackers, customTrackers)
        for (var i=0; i<trackers.length; ++i) {
            var key=trackers[i]
            if (key === "life" || key === "commander_damage") continue
            var def=all.find(function(t) { return t.id === key })
            rows.push({id:key, label:def ? def.label : key,
                       icon:def && def.icon ? def.icon : "", custom:!!def && customTrackers.some(function(c) {return c.id===key})})
        }
        return rows
    }

    function reorderTracker(id, target) {
        var next=trackers.slice()
        var source=next.indexOf(id)
        if (source < 0 || target < 0 || target >= next.length || source === target) return
        next.splice(source,1)
        next.splice(target,0,id)
        trackers=next
    }

    function startingValue(id) {
        return startingValues[id] === undefined ? (id === "life" ? 40 : 0) : startingValues[id]
    }
    function setStartingValue(id, value) {
        var next={}
        for (var key in startingValues) next[key]=startingValues[key]
        next[id]=value
        startingValues=next
    }
    property bool creating: profileId.length === 0

    property var basicTrackers: [
        { id: "poison", label: "Poison", icon: "poison" },
        { id: "rad", label: "Radiation", icon: "rad" },
        { id: "commander_casts", label: "Commander Casts", icon: "commander_casts" },
        { id: "commander_deaths", label: "Commander Deaths", icon: "commander_deaths" }
    ]
    property var mechanicTrackers: [
        { id: "experience", label: "Experience", icon: "experience" },
        { id: "energy", label: "Energy", icon: "energy" },
        { id: "treasures", label: "Treasures", icon: "treasures" },
        { id: "storm", label: "Storm count", icon: "storm" },
        { id: "speed", label: "Speed", icon: "speed" },
        { id: "ring", label: "Ring temptation", icon: "ring" }
    ]
    property var statusTrackers: [
        { id: "day_night", label: "Day / night", icon: "day_night" }
    ]
    property var extraTrackers: [
        { id: "mana_blue", label: "Blue Mana", icon: "mana_blue" },
        { id: "mana_red", label: "Red Mana", icon: "mana_red" },
        { id: "mana_green", label: "Green Mana", icon: "mana_green" },
        { id: "mana_black", label: "Black Mana", icon: "mana_black" },
        { id: "mana_white", label: "White Mana", icon: "mana_white" },
        { id: "turn", label: "Turn number", icon: "turn" }
    ]
    property var groups: [
        { title: "Common Counters", description: "Choose only the optional counters this deck needs.", symbol: "✦", items: basicTrackers },
        { title: "Deck Mechanics", description: "Include only what your deck actually uses.", symbol: "ϟ", items: mechanicTrackers },
        { title: "Game States", description: "Situational effects and player statuses.", symbol: "♛", items: statusTrackers },
        { title: "Extras", description: "Optional utilities for your deck.", symbol: "⊕", items: extraTrackers }
    ]

    function open(id) {
        var d = id ? deckStore.deck(id) : {}
        profileId = d.id || ""
        deckName.text = d.name || ""
        commanderName.text = d.commander || ""
        deckListUrl.text = d.deckUrl || ""
        artworkPath = d.artwork || ""
        artworkUrl = d.artworkUrl || ""
        // Life and commander damage are permanent. Casts and deaths are
        // optional counters, deliberately selected per deck.
        trackers = d.id ? (d.trackers || []).filter(function(id) {
            return id !== "life" && id !== "commander_damage"
        }) : []
        colors = (d.colors || []).slice()
        startingValues = d.startingValues || ({})
        customTrackers = (d.customTrackers || []).slice()
        customEmblems = (d.customEmblems || []).slice()
        validationMessage.text = ""
        pageScroll.contentY = 0
        deckName.forceActiveFocus()
    }

    function toggleTracker(id) {
        var next = trackers.slice()
        var index = next.indexOf(id)
        if (index < 0) next.push(id)
        else next.splice(index, 1)
        trackers = next
    }

    function removeCustomTracker(id) {
        customTrackers=customTrackers.filter(function(c) { return c.id !== id })
        trackers=trackers.filter(function(t) { return t !== id })
        var next={}
        for (var key in startingValues) if(key !== id) next[key]=startingValues[key]
        startingValues=next
    }

    function toggleColor(id) {
        var next = colors.slice()
        var index = next.indexOf(id)
        if (index < 0) next.push(id)
        else next.splice(index, 1)
        colors = next
    }

    function saveDeck() {
        if (!deckName.text.trim()) {
            validationMessage.text = "A deck name is required."
            return
        }
        validationMessage.text = ""
        if(deckStore.saving) return
        deckStore.saveDeckAsync({
            id: profileId,
            name: deckName.text.trim(),
            commander: commanderName.text.trim(),
            artwork: artworkPath,
            deckUrl: deckListUrl.text.trim(),
            customTrackers: customTrackers,
            customEmblems: customEmblems,
            trackers: trackers,
            startingValues: startingValues,
            colors: colors
        })
    }
    Connections {
        target: deckStore
        function onSaveFinished(id, error) {
            if (error.length) validationMessage.text = error
            else if (id.length) editor.saved(id)
        }
    }

    function accentColor() {
        if (colors.indexOf("R") >= 0) return "#B66D50"
        if (colors.indexOf("G") >= 0) return "#408F78"
        if (colors.indexOf("U") >= 0) return "#4F82B4"
        if (colors.indexOf("B") >= 0) return "#785A9B"
        if (colors.indexOf("W") >= 0) return "#CEB16D"
        return "#C79656"
    }

    FileDialog {
        id: artworkDialog
        title: "Choose commander or deck artwork"
        nameFilters: ["Image files (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"]
        onAccepted: {
            var path = deckStore.importArtwork(selectedFile)
            if (path) {
                editor.artworkPath = path
                editor.artworkUrl = deckStore.localImageUrl(path)
            }
        }
    }

    Flickable {
        id: pageScroll
        anchors.fill: parent
        enabled: !deckStore.saving
        interactive: orderList.dragIndex < 0
        clip: true
        contentWidth: width
        contentHeight: editorColumn.implicitHeight + 65
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
            contentItem: Rectangle { radius: 5; color: "#56677A" }
        }

        Column {
            id: editorColumn
            x: 32
            y: 27
            width: pageScroll.width - 66
            spacing: 24

            Row {
                width: parent.width
                height: 34
                Text {
                    text: "‹  BACK TO DECKS"
                    color: backArea.containsMouse ? "#FFE2AD" : "#BFC8D3"
                    font.family: "Segoe UI"
                    font.pixelSize: 12
                    font.bold: true
                    font.letterSpacing: 1.4
                    anchors.verticalCenter: parent.verticalCenter
                    MouseArea {
                        id: backArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: editor.back()
                    }
                }
            }

            Rectangle {
                id: hero
                width: parent.width
                height: 190
                radius: 16
                color: "#282333"
                clip: true
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "#2A2330" }
                    GradientStop { position: .52; color: editor.accentColor() }
                    GradientStop { position: 1; color: "#1B2635" }
                }

                Canvas {
                    anchors.fill: parent
                    onPaint: {
                        var c = getContext("2d"), w=width, h=height
                        c.strokeStyle="rgba(255,231,188,.28)"
                        c.lineWidth=1.2
                        for(var i=0;i<5;i++) {
                            c.beginPath();c.arc(w*.87,h*.42,42+i*28,Math.PI*.81,Math.PI*1.95);c.stroke()
                        }
                        c.fillStyle="rgba(12,18,28,.44)"
                        c.beginPath();c.moveTo(w*.47,h);c.lineTo(w*.68,h*.46)
                        c.lineTo(w*.73,h*.62);c.lineTo(w*.91,h*.26)
                        c.lineTo(w,h*.67);c.lineTo(w,h);c.fill()
                    }
                }

                Image {
                    anchors.fill: parent
                    source: editor.artworkUrl
                    visible: status === Image.Ready
                    fillMode: Image.PreserveAspectCrop
                    opacity: .62
                    asynchronous: true
                    sourceSize.width: 1280
                    sourceSize.height: 720
                }

                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "#F00C121D" }
                        GradientStop { position: .58; color: "#660C121D" }
                        GradientStop { position: 1; color: "#100C121D" }
                    }
                }

                Column {
                    anchors.left: parent.left
                    anchors.leftMargin: 31
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 9
                    Text {
                        text: editor.creating ? "A NEW LEGEND BEGINS" : "YOUR COMMAND ZONE"
                        color: "#F1C880"
                        font.family: "Segoe UI"
                        font.pixelSize: 11
                        font.letterSpacing: 2.4
                        font.bold: true
                    }
                    Text {
                        width: Math.min(730, hero.width - 65)
                        text: deckName.text.trim() || "Name your next legend"
                        color: "#FFF5E7"
                        font.family: "Georgia"
                        font.bold: true
                        font.pixelSize: 33
                        elide: Text.ElideRight
                    }
                    Text {
                        text: editor.creating ? "Create a commander deck profile" :
                              (commanderName.text.trim() || "Choose a commander")
                        color: "#E3D9CB"
                        font.family: "Segoe UI"
                        font.pixelSize: 14
                    }
                }
                Rectangle {
                    anchors.fill: parent
                    radius: parent.radius
                    color: "transparent"
                    border.color: "#786452"
                }
            }

            Row {
                width: parent.width
                spacing: 23

                Column {
                    id: artColumn
                    width: Math.min(268, editorColumn.width * .31)
                    spacing: 12

                    Rectangle {
                        id: artFrame
                        width: parent.width
                        height: 298
                        radius: 14
                        color: "#162131"
                        border.color: "#A57B4A"
                        border.width: 1
                        clip: true

                        Canvas {
                            anchors.fill: parent
                            visible: !editor.artworkUrl
                            onPaint: {
                                var c=getContext("2d"),w=width,h=height
                                var gr=c.createLinearGradient(0,0,w,h)
                                gr.addColorStop(0,"#463747")
                                gr.addColorStop(.42,"#675041")
                                gr.addColorStop(1,"#141B29")
                                c.fillStyle=gr;c.fillRect(0,0,w,h)
                                c.fillStyle="rgba(249,195,114,.18)"
                                c.beginPath();c.arc(w*.6,h*.33,85,0,Math.PI*2);c.fill()
                                c.fillStyle="rgba(10,17,29,.65)"
                                c.beginPath();c.moveTo(0,h*.83);c.lineTo(w*.31,h*.57)
                                c.lineTo(w*.51,h*.73);c.lineTo(w*.74,h*.48)
                                c.lineTo(w,h*.65);c.lineTo(w,h);c.lineTo(0,h);c.fill()
                            }
                        }

                        Image {
                            anchors.fill: parent
                            source: editor.artworkUrl
                            visible: status === Image.Ready
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            sourceSize.width: 540
                            sourceSize.height: 600
                        }
                        Column {
                            anchors.centerIn: parent
                            spacing: 10
                            visible: !editor.artworkUrl
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "✧"
                                color: "#E4B974"
                                font.pixelSize: 52
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "YOUR ARTWORK"
                                color: "#F4DBAF"
                                font.family: "Segoe UI"
                                font.pixelSize: 12
                                font.bold: true
                                font.letterSpacing: 2
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "PNG  •  JPG  •  WEBP"
                                color: "#B2A7AA"
                                font.pixelSize: 10
                            }
                        }
                    }

                    Rectangle {
                        width: parent.width
                        height: 43; radius: 10
                        color: imageHover.containsMouse ? "#293648" : "#1C2735"
                        border.color: "#536075"
                        Text {
                            anchors.centerIn: parent
                            text: "▧   " + (editor.artworkPath ? "Change artwork" : "Import artwork")
                            color: "#F1E8DA"
                            font.family: "Segoe UI"
                            font.pixelSize: 13
                            font.bold: true
                        }
                        MouseArea {
                            id: imageHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: artworkDialog.open()
                        }
                    }

                    Text {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: "Imported images stay on this computer."
                        color: "#8998AA"
                        font.family: "Segoe UI"
                        font.pixelSize: 11
                        horizontalAlignment: Text.AlignHCenter
                    }
                }

                Column {
                    width: editorColumn.width - artColumn.width - 23
                    spacing: 20

                    Text {
                        text: "DECK DETAILS"
                        font.family: "Segoe UI"
                        font.pixelSize: 11
                        color: "#DBB16B"
                        font.bold: true
                        font.letterSpacing: 2
                    }

                    Column {
                        width: parent.width
                        spacing: 7
                        Text {
                            text: "Deck name"
                            color: "#C7D1DD"
                            font.family: "Segoe UI"
                            font.pixelSize: 13
                        }
                        TextField {
                            id: deckName
                            width: parent.width
                            height: 48
                            font.family: "Segoe UI"
                            font.pixelSize: 15
                            color: "#FFF7E8"
                            placeholderText: "e.g. Krenko Goblins"
                            placeholderTextColor: "#71839A"
                            selectByMouse: true
                            background: Rectangle {
                                radius: 10
                                color: "#151D29"
                                border.width: 1
                                border.color: deckName.activeFocus ? "#CCA368" : "#394657"
                            }
                        }
                    }

                    Column {
                        width: parent.width
                        spacing: 7
                        Text {
                            text: "Commander name"
                            color: "#C7D1DD"
                            font.family: "Segoe UI"
                            font.pixelSize: 13
                        }
                        TextField {
                            id: commanderName
                            width: parent.width
                            height: 48
                            font.family: "Segoe UI"
                            font.pixelSize: 15
                            color: "#FFF7E8"
                            placeholderText: "e.g. Krenko, Mob Boss"
                            placeholderTextColor: "#71839A"
                            selectByMouse: true
                            background: Rectangle {
                                radius: 10
                                color: "#151D29"
                                border.width: 1
                                border.color: commanderName.activeFocus ? "#CCA368" : "#394657"
                            }
                        }
                    }

                    Column {
                        width: parent.width
                        spacing: 7
                        Text {
                            text: "Deck list URL"
                            color: "#C7D1DD"
                            font.family: "Segoe UI"
                            font.pixelSize: 13
                        }
                        Row {
                            width: parent.width
                            height: 48
                            spacing: 10
                            TextField {
                                id: deckListUrl
                                width: parent.width - 112
                                height: 48
                                font.family: "Segoe UI"
                                font.pixelSize: 13
                                color: "#FFF7E8"
                                placeholderText: "https://moxfield.com/decks/..."
                                placeholderTextColor: "#71839A"
                                selectByMouse: true
                                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoPredictiveText
                                background: Rectangle {
                                    radius: 10
                                    color: "#151D29"
                                    border.width: 1
                                    border.color: deckListUrl.activeFocus ? "#CCA368" : "#394657"
                                }
                            }
                            Rectangle {
                                width: 102; height: 48
                                radius: 10
                                color: linkHover.containsMouse ? "#33372F" : "#222A32"
                                border.color: "#9E7E4C"
                                opacity: deckListUrl.text.trim().length > 0 ? 1 : 0.45
                                Text {
                                    anchors.centerIn: parent
                                    text: "↗  Open"
                                    color: "#F5D394"
                                    font.family: "Segoe UI"
                                    font.pixelSize: 13
                                    font.bold: true
                                }
                                MouseArea {
                                    id: linkHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: deckListUrl.text.trim().length > 0
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: deckStore.openDeckUrl(deckListUrl.text.trim())
                                }
                            }
                        }
                        Text {
                            width: parent.width
                            text: "Link to your Moxfield, Archidekt, MTGGoldfish, or other deck list."
                            color: "#8392A7"
                            font.family: "Segoe UI"
                            font.pixelSize: 11
                        }
                    }

                    Column {
                        spacing: 10
                        Text {
                            text: "Color identity  ·  optional"
                            color: "#C7D1DD"
                            font.family: "Segoe UI"
                            font.pixelSize: 13
                        }
                        Row {
                            spacing: 12
                            Repeater {
                                model: [
                                    { code:"W", color:"#E9D5A7", ink:"#312C25", label:"White" },
                                    { code:"U", color:"#3B90CC", ink:"#FFFFFF", label:"Blue" },
                                    { code:"B", color:"#77717D", ink:"#FFFFFF", label:"Black" },
                                    { code:"R", color:"#D65245", ink:"#FFFFFF", label:"Red" },
                                    { code:"G", color:"#39946C", ink:"#FFFFFF", label:"Green" }
                                ]
                                Rectangle {
                                    required property var modelData
                                    property bool chosen: editor.colors.indexOf(modelData.code) !== -1
                                    width: 42; height: 42
                                    radius: 21
                                    color: modelData.color
                                    opacity: chosen ? 1 : .58
                                    border.color: chosen ? "#FFF4D8" : "#525864"
                                    border.width: chosen ? 3 : 1
                                    scale: chosen ? 1.05 : 1
                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.code
                                        color: modelData.ink
                                        font.family: "Segoe UI"
                                        font.pixelSize: 17
                                        font.bold: true
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: editor.toggleColor(modelData.code)
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        width: parent.width
                        height: 58
                        radius: 10
                        color: "#171F2A"
                        border.color: "#324052"
                        Row {
                            anchors.left: parent.left
                            anchors.leftMargin: 18
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 14
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: "✦"
                                color: "#EDBF71"
                                font.pixelSize: 25
                            }
                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 3
                                Text {
                                    text: editor.trackers.length + " active trackers"
                                    color: "#F2E7D3"
                                    font.family: "Segoe UI"
                                    font.pixelSize: 14
                                    font.bold: true
                                }
                                Text {
                                    text: "Custom to this deck — not tied to the commander card."
                                    color: "#9BA8BA"
                                    font.family: "Segoe UI"
                                    font.pixelSize: 11
                                }
                            }
                        }
                    }
                }
            }

            Column {
                width: parent.width
                spacing: 6
                Text {
                    text: "Counters & trackers"
                    color: "#FFF3E1"
                    font.family: "Georgia"
                    font.pixelSize: 28
                    font.bold: true
                }
                Text {
                    text: "Life and commander damage always appear. Select the optional counters this deck needs."
                    color: "#A4B0BF"
                    font.family: "Segoe UI"
                    font.pixelSize: 12
                }
            }

            Repeater {
                model: editor.groups
                Rectangle {
                    required property var modelData
                    property var groupInfo: modelData
                    width: editorColumn.width
                    height: groupColumn.implicitHeight + 38
                    radius: 14
                    color: "#121A25"
                    border.color: "#303C4C"
                    border.width: 1

                    Column {
                        id: groupColumn
                        x: 20
                        y: 19
                        width: parent.width - 40
                        spacing: 15

                        Row {
                            spacing: 12
                            Text {
                                text: groupInfo.symbol
                                color: "#E6B96D"
                                font.pixelSize: 23
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                text: groupInfo.title
                                color: "#F5E9D8"
                                font.family: "Segoe UI"
                                font.pixelSize: 17
                                font.bold: true
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                text: "  " + groupInfo.description
                                color: "#8E9BAD"
                                font.family: "Segoe UI"
                                font.pixelSize: 11
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }

                        Flow {
                            width: parent.width
                            spacing: 10
                            Repeater {
                                model: groupInfo.items
                                CounterChip {
                                    required property var modelData
                                    label: modelData.label
                                    iconId: modelData.icon
                                    checked: editor.trackers.indexOf(modelData.id) !== -1
                                    onToggled: editor.toggleTracker(modelData.id)
                                }
                            }
                        }
                    }
                }
            }

            DefinitionEditor {
                width: parent.width
                heading: "Custom Counters"
                description: "Extras: create a named counter with an uploaded 24 × 24 icon."
                kind: "counter"
                definitions: editor.customTrackers
                selectedIds: editor.trackers
                onDefinitionsChangedByUser: function(entries) { editor.customTrackers=entries }
                onAdded: function(id) { if(editor.trackers.indexOf(id)<0) editor.trackers=editor.trackers.concat([id]) }
                onRemoved: function(id) { editor.removeCustomTracker(id) }
                onToggleRequested: function(id) { editor.toggleTracker(id) }
            }
            DefinitionEditor {
                width: parent.width
                heading: "Binary Emblems"
                description: "Create named on/off effects for this deck with your own icons. Toggle them on the device in Active Effects."
                kind: "emblem"
                definitions: editor.customEmblems
                onDefinitionsChangedByUser: function(entries) { editor.customEmblems=entries }
                onRemoved: function(id) {
                    editor.customEmblems=editor.customEmblems.filter(function(c) { return c.id !== id })
                }
            }

            Rectangle {
                width: parent.width
                height: orderColumn.implicitHeight + 38
                radius: 14
                color: "#121A25"
                border.color: "#675238"
                border.width: 1
                Column {
                    id: orderColumn
                    x: 20
                    y: 19
                    width: parent.width - 40
                    spacing: 10
                    Text {
                        text: "Tracker Order"
                        color: "#F5E9D8"
                        font.family: "Segoe UI"
                        font.pixelSize: 17
                        font.bold: true
                    }
                    Text {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: "Drag and drop counters to reorder them. Each device page shows two counters, left then right."
                        color: "#9BA8BA"
                        font.family: "Segoe UI"
                        font.pixelSize: 12
                    }
                    Text {
                        visible: editor.trackers.length === 0
                        text: "Select trackers or add a custom counter above."
                        color: "#9BA8BA"
                        font.pixelSize: 12
                    }
                    Item {
                        id: orderList
                        width: orderColumn.width
                        height: rows.length ? rows.length*stride-8 : 0
                        property var rows: editor.startingRows.slice(2)
                        property int stride: 54
                        property int dragIndex: -1
                        property int targetIndex: -1
                        property real dragY: 0
                        property real grabOffset: 0
                        property real pointerY: 0
                        function updateDrag(y) {
                            pointerY=y
                            dragY=Math.max(0,Math.min((rows.length-1)*stride,y-grabOffset))
                            targetIndex=Math.max(0,Math.min(rows.length-1,Math.round(dragY/stride)))
                        }
                        function finish(commit) {
                            if(dragIndex<0) return
                            var id=rows[dragIndex].id
                            var target=targetIndex
                            dragIndex=-1
                            targetIndex=-1
                            if(commit) editor.reorderTracker(id,target)
                        }
                        Timer {
                            interval: 16
                            repeat: true
                            running: orderList.dragIndex>=0
                            onTriggered: {
                                var p=orderList.mapToItem(pageScroll,0,orderList.pointerY)
                                var dy=p.y<45 ? -12 : p.y>pageScroll.height-45 ? 12 : 0
                                if(!dy) return
                                var old=pageScroll.contentY
                                pageScroll.contentY=Math.max(0,Math.min(pageScroll.contentHeight-pageScroll.height,old+dy))
                                if(pageScroll.contentY!==old)
                                    orderList.updateDrag(orderList.pointerY+pageScroll.contentY-old)
                            }
                        }
                        Repeater {
                            model: orderList.rows
                            Rectangle {
                                id: orderRow
                                required property var modelData
                                required property int index
                                width: orderList.width
                                height: 46
                                radius: 8
                                z: orderList.dragIndex===index ? 2 : 0
                                y: {
                                    var from=orderList.dragIndex, to=orderList.targetIndex
                                    if(from===index) return orderList.dragY
                                    var row=index
                                    if(from>=0 && from<to && index>from && index<=to) row--
                                    else if(from>=0 && to<from && index>=to && index<from) row++
                                    return row*orderList.stride
                                }
                                color: orderList.dragIndex===index ? "#354353" : "#1B2735"
                                border.color: orderList.dragIndex===index ? "#E6B96D" : "#303C4C"
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 12
                                    Text {
                                        text: "⠿"
                                        color: "#D6B67D"
                                        font.pixelSize: 23
                                    }
                                    Text {
                                        Layout.preferredWidth: 95
                                        text: {
                                            var n=orderList.dragIndex===orderRow.index ?
                                                orderList.targetIndex : Math.round(orderRow.y/orderList.stride)
                                            return "Page "+(Math.floor(n/2)+1)+(n%2===0?" · Left":" · Right")
                                        }
                                        color: "#D6B67D"
                                        font.pixelSize: 11
                                    }
                                    Image {
                                        Layout.preferredWidth: 24
                                        Layout.preferredHeight: 24
                                        visible: orderRow.modelData.custom && !!orderRow.modelData.icon
                                        source: visible ? deckStore.localImageUrl(orderRow.modelData.icon) : ""
                                        fillMode: Image.PreserveAspectFit
                                        asynchronous: true
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: orderRow.modelData.label
                                        color: "#F5E9D8"
                                        font.family: "Segoe UI"
                                        font.pixelSize: 14
                                        elide: Text.ElideRight
                                    }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    preventStealing: true
                                    cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                    onPressed: function(mouse) {
                                        orderList.grabOffset=mouse.y
                                        orderList.dragIndex=orderRow.index
                                        orderList.targetIndex=orderRow.index
                                        orderList.dragY=orderRow.y
                                        orderList.pointerY=orderRow.y+mouse.y
                                    }
                                    onPositionChanged: function(mouse) {
                                        if(pressed && orderList.dragIndex===orderRow.index)
                                            orderList.updateDrag(mapToItem(orderList,mouse.x,mouse.y).y)
                                    }
                                    onReleased: orderList.finish(true)
                                    onCanceled: orderList.finish(false)
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: defaultsColumn.implicitHeight + 38
                radius: 14
                color: "#121A25"
                border.color: "#675238"
                border.width: 1

                Column {
                    id: defaultsColumn
                    x: 20
                    y: 19
                    width: parent.width - 40
                    spacing: 12
                    Text {
                        text: "Starting Values"
                        color: "#F5E9D8"
                        font.family: "Segoe UI"
                        font.pixelSize: 17
                        font.bold: true
                    }
                    Text {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: "Applied only when you start a new game. Life defaults to 40; other counters default to 0."
                        color: "#9BA8BA"
                        font.family: "Segoe UI"
                        font.pixelSize: 12
                    }
                    Repeater {
                        model: editor.startingRows
                        RowLayout {
                            required property var modelData
                            width: defaultsColumn.width
                            spacing: 12
                            Text {
                                Layout.fillWidth: true
                                text: modelData.label
                                color: "#F5E9D8"
                                font.family: "Segoe UI"
                                font.pixelSize: 14
                                elide: Text.ElideRight
                            }
                            SpinBox {
                                Layout.preferredWidth: 144
                                from: modelData.id === "life" ? -999 : 0
                                to: modelData.id === "commander_damage" ? 999 : 9999
                                value: editor.startingValue(modelData.id)
                                editable: true
                                onValueModified: editor.setStartingValue(modelData.id, value)
                            }
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: "#374355"
            }

            Row {
                width: parent.width
                height: 51
                spacing: 13

                Rectangle {
                    visible: !editor.creating
                    width: 152; height: 48; radius: 10
                    color: deleteHover.containsMouse ? "#381D26" : "#211821"
                    border.color: "#A64C50"
                    Text {
                        anchors.centerIn: parent
                        text: "Delete Deck"
                        color: "#FF8D85"
                        font.family: "Segoe UI"
                        font.pixelSize: 13
                        font.bold: true
                    }
                    MouseArea {
                        id: deleteHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: confirmDelete.open()
                    }
                }

                Item { width: Math.max(10, editorColumn.width - (editor.creating ? 357 : 522)); height: 1 }

                Rectangle {
                    width: 154; height: 48; radius: 10
                    color: discardHover.containsMouse ? "#2D3643" : "#202835"
                    border.color: "#48576B"
                    Text {
                        anchors.centerIn: parent
                        text: "Discard changes"
                        color: "#D3D8E0"
                        font.family: "Segoe UI"
                        font.pixelSize: 13
                    }
                    MouseArea {
                        id: discardHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: editor.back()
                    }
                }

                Rectangle {
                    width: 180; height: 48; radius: 10
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#F4CC7B" }
                        GradientStop { position: 1; color: "#B9873B" }
                    }
                    border.color: "#FFE3A3"
                    Text {
                        anchors.centerIn: parent
                        text: deckStore.saving ? "Saving…" : editor.creating ? "✦  Create Deck" : "✓  Save Changes"
                        color: "#21170D"
                        font.family: "Segoe UI"
                        font.pixelSize: 14
                        font.bold: true
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: editor.saveDeck()
                    }
                }
            }

            Text {
                id: validationMessage
                text: ""
                color: "#F28A84"
                font.family: "Segoe UI"
                font.pixelSize: 12
                visible: text.length > 0
            }
        }
    }

    Popup {
        id: confirmDelete
        modal: true
        focus: true
        width: 395
        height: 230
        x: Math.round((editor.width-width)/2)
        y: Math.round((editor.height-height)/2)
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle {
            color: "#18212F"
            radius: 16
            border.color: "#8D534C"
            border.width: 1
        }

        contentItem: Column {
            spacing: 17
            Text {
                text: "Permanently delete this deck?"
                color: "#F8EDDB"
                font.family: "Georgia"
                font.pixelSize: 22
                font.bold: true
            }
            Text {
                text: "Delete “" + deckName.text + "”? This removes its saved profile. Imported artwork files are kept."
                width: parent.width
                wrapMode: Text.WordWrap
                color: "#B7C3CF"
                font.family: "Segoe UI"
                font.pixelSize: 13
            }
            Row {
                spacing: 14
                Button {
                    text: "Cancel"
                    onClicked: confirmDelete.close()
                }
                Button {
                    text: "Delete deck"
                    onClicked: {
                        if (deckStore.deleteDeck(editor.profileId)) {
                            confirmDelete.close()
                            editor.deleted()
                        }
                    }
                }
            }
        }
    }
}
