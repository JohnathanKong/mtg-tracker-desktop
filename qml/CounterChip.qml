import QtQuick 2.15

Item {
    id: chip
    property string label: ""
    property string iconId: "custom"
    property string customIconUrl: ""
    readonly property var iconOrder: ["poison","rad","commander_deaths","experience","energy","treasures","storm","tickets","speed","ring","dungeon","monarch","initiative","citys_blessing","day_night","emblems","mana_pool","turn","custom"]
    readonly property var manaOrder: ["mana_blue","mana_red","mana_green","mana_black","mana_white"]
    readonly property int manaIndex: manaOrder.indexOf(iconId)
    readonly property var commanderOrder: ["commander_casts","commander_deaths"]
    readonly property int commanderIndex: commanderOrder.indexOf(iconId)
    readonly property int iconIndex: {
        var n = iconOrder.indexOf(iconId)
        return n < 0 ? iconOrder.length - 1 : n
    }
    property bool checked: false
    signal toggled()

    // Reserve enough space for glyph, label, checkbox, and all their margins.
    // Do not truncate tracker names: the Flow will wrap whole chips instead.
    implicitWidth: Math.max(136, labelText.implicitWidth + glyph.width + 84)
    implicitHeight: 48
    width: implicitWidth
    height: implicitHeight

    Rectangle {
        id: surface
        anchors.fill: parent
        radius: 11
        color: chip.checked ? "#302C26" : hover.containsMouse ? "#202936" : "#151D28"
        border.color: chip.checked ? "#D5A956" : hover.containsMouse ? "#53617A" : "#2B3443"
        border.width: chip.checked ? 1.4 : 1
    }

    // The same 24px native sprites and exact colors as the ESP32.
    // One cached image, clipped to the selected tracker ID.
    Item {
        id: glyph
        anchors.left: parent.left
        anchors.leftMargin: 15
        anchors.verticalCenter: parent.verticalCenter
        width: 24
        height: 24
        clip: true
        Image {
            visible: !chip.customIconUrl
            source: chip.commanderIndex >= 0 ? "qrc:/assets/tracker_icons/commander_atlas.png" :
                    chip.manaIndex >= 0 ? "qrc:/assets/tracker_icons/mana_atlas.png" :
                    "qrc:/assets/tracker_icons/atlas.png"
            x: 0
            y: -(chip.commanderIndex >= 0 ? chip.commanderIndex : chip.manaIndex >= 0 ? chip.manaIndex : chip.iconIndex) * 24
            width: 24
            height: (chip.commanderIndex >= 0 ? chip.commanderOrder.length : chip.manaIndex >= 0 ? chip.manaOrder.length : chip.iconOrder.length) * 24
            fillMode: Image.Stretch
            smooth: true
        }
        Image {
            anchors.fill: parent
            source: chip.customIconUrl
            visible: !!chip.customIconUrl
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            sourceSize.width: 24
            sourceSize.height: 24
        }
    }

    Text {
        id: labelText
        anchors.left: glyph.right
        anchors.leftMargin: 10
        anchors.right: status.left
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        text: chip.label
        color: chip.checked ? "#FFF7E7" : "#CAD3DF"
        wrapMode: Text.NoWrap
        elide: Text.ElideNone
        font.family: "Segoe UI"
        font.pixelSize: 13
        font.weight: chip.checked ? Font.DemiBold : Font.Normal
    }

    Rectangle {
        id: status
        width: 19; height: 19
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        radius: 5
        color: chip.checked ? "#D8AC5D" : "transparent"
        border.color: chip.checked ? "#F2CA80" : "#5A6678"
        border.width: 1
        Text {
            anchors.centerIn: parent
            text: "✓"
            color: "#18140D"
            font.bold: true
            font.pixelSize: 13
            visible: chip.checked
        }
    }

    MouseArea {
        id: hover
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: chip.toggled()
    }
}
