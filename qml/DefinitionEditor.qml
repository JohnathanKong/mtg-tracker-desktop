import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Dialogs

Rectangle {
    id: panel
    property string heading: ""
    property string description: ""
    property string kind: "counter"
    property var definitions: []
    property var selectedIds: []
    signal definitionsChangedByUser(var entries)
    signal added(string id)
    signal removed(string id)
    signal toggleRequested(string id)
    height: content.implicitHeight+38
    radius: 14
    color: "#121A25"
    border.color: "#675238"
    function edit(entry) {
        entryDialog.editId=entry ? entry.id : ""
        entryDialog.iconPath=entry ? (entry.icon || "") : ""
        entryName.text=entry ? entry.label : ""
        entryDialog.error=""
        entryDialog.open()
    }
    function saveEntry() {
        var name=entryName.text.trim()
        if(!name.length || !entryDialog.iconPath.length ||
            !deckStore.localImageUrl(entryDialog.iconPath).length) {
            entryDialog.error="A name and a readable icon are required."
            return
        }
        if(definitions.some(function(c) {
            return c.id!==entryDialog.editId && c.label.toLowerCase()===name.toLowerCase()
        })) {
            entryDialog.error="That name is already in use."
            return
        }
        if(!entryDialog.editId.length && definitions.length>=100) {
            entryDialog.error="A deck can have up to 100 definitions of this type."
            return
        }
        var isNew=!entryDialog.editId.length
        var id=isNew ? (kind==="counter"?"custom-":"emblem-")+Date.now().toString(36)+"-"+Math.floor(Math.random()*0xFFFFFF).toString(36) : entryDialog.editId
        var item={id:id,label:name,icon:entryDialog.iconPath}
        var next=definitions.slice()
        if(isNew) next.push(item)
        else next=next.map(function(c) { return c.id===id?item:c })
        definitionsChangedByUser(next)
        if(isNew) added(id)
        entryDialog.close()
    }
    Column {
        id: content
        x:20; y:19; width:parent.width-40
        spacing:12
        RowLayout {
            width:parent.width
            Text {
                Layout.fillWidth:true
                text:panel.heading
                color:"#F5E9D8"
                font.pixelSize:17
                font.bold:true
            }
            Button {
                text:panel.kind==="counter"?"+ Add Counter":"+ Add Emblem"
                onClicked:panel.edit(null)
            }
        }
        Text {
            width:parent.width
            text:panel.description
            wrapMode:Text.WordWrap
            color:"#9BA8BA"
            font.pixelSize:12
        }
        Text {
            visible:panel.definitions.length===0
            text:panel.kind==="counter"?"No custom counters yet.":"No custom emblems yet."
            color:"#8192A6"
            font.pixelSize:12
        }
        Repeater {
            model:panel.definitions
            Rectangle {
                required property var modelData
                width:content.width
                height:60
                radius:8
                color:"#1B2735"
                border.color:"#303C4C"
                RowLayout {
                    anchors.fill:parent
                    anchors.margins:10
                    spacing:12
                    Rectangle {
                        Layout.preferredWidth:40
                        Layout.preferredHeight:40
                        radius:6
                        color:"#0D1721"
                        Image {
                            anchors.centerIn:parent
                            width:24;height:24
                            source:deckStore.localImageUrl(modelData.icon || "")
                            fillMode:Image.PreserveAspectFit
                            asynchronous:true
                        }
                        Text {
                            anchors.centerIn:parent
                            text:"?"
                            color:"#D6B67D"
                            visible:!deckStore.localImageUrl(modelData.icon || "").length
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth:true
                        spacing:2
                        Text {
                            Layout.fillWidth:true
                            text:modelData.label
                            color:"#F5E9D8"
                            elide:Text.ElideRight
                            font.pixelSize:14
                        }
                        Text {
                            text:!modelData.icon?"Legacy counter · add icon":
                                 panel.kind==="emblem"?"Binary · on / off":"Numeric counter"
                            color:"#9BA8BA"
                            font.pixelSize:11
                        }
                    }
                    CheckBox {
                        visible:panel.kind==="counter"
                        text:"Enabled"
                        checked:panel.selectedIds.indexOf(modelData.id)>=0
                        onClicked:panel.toggleRequested(modelData.id)
                    }
                    Button { text:"Edit";onClicked:panel.edit(modelData) }
                    Button { text:"Remove";onClicked:panel.removed(modelData.id) }
                }
            }
        }
    }
    FileDialog {
        id: iconDialog
        title:"Choose a small icon"
        nameFilters:["Image files (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"]
        onAccepted: {
            var path=deckStore.importIcon(selectedFile)
            if(path.length) {entryDialog.iconPath=path;entryDialog.error=""}
            else entryDialog.error=deckStore.lastError()
        }
    }
    Dialog {
        id:entryDialog
        parent:Overlay.overlay
        anchors.centerIn:parent
        width:440
        modal:true
        title:(editId.length?"Edit ":"Add ")+(panel.kind==="counter"?"custom counter":"binary emblem")
        property string editId:""
        property string iconPath:""
        property string error:""
        contentItem:ColumnLayout {
            spacing:12
            Text {text:"Name";color:"#F5E9D8"}
            TextField {
                id:entryName
                Layout.fillWidth:true
                maximumLength:35
                placeholderText:panel.kind==="counter"?"e.g. Goblins created":"e.g. Flying"
                selectByMouse:true
            }
            RowLayout {
                Rectangle {
                    Layout.preferredWidth:80
                    Layout.preferredHeight:80
                    radius:8
                    color:"#101821"
                    Image {
                        anchors.centerIn:parent
                        width:48;height:48
                        source:deckStore.localImageUrl(entryDialog.iconPath)
                        smooth:false
                        fillMode:Image.PreserveAspectFit
                    }
                }
                ColumnLayout {
                    Layout.fillWidth:true
                    Button {text:entryDialog.iconPath.length?"Change icon":"Choose icon";onClicked:iconDialog.open()}
                    Text {
                        Layout.fillWidth:true
                        text:"Converted to a 24 × 24 transparent PNG."
                        wrapMode:Text.WordWrap
                        color:"#9BA8BA"
                        font.pixelSize:11
                    }
                }
            }
            Text {
                Layout.fillWidth:true
                visible:entryDialog.error.length>0
                text:entryDialog.error
                wrapMode:Text.WordWrap
                color:"#F29B87"
            }
            RowLayout {
                Layout.alignment:Qt.AlignRight
                Button {text:"Cancel";onClicked:entryDialog.close()}
                Button {text:entryDialog.editId.length?"Save":"Add";onClicked:panel.saveEntry()}
            }
        }
        background:Rectangle {color:"#18212F";radius:12;border.color:"#675238"}
    }
}
