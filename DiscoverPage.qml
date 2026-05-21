import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects

Item {
    id: discoverPage
    property var radio
    property color accent

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 40
        spacing: 30

        RowLayout {
            Layout.fillWidth: true
            Text { text: "Yeni Keşfet"; color: "#FFF"; font.pixelSize: 32; font.weight: Font.Bold }
            Item { Layout.fillWidth: true }
            
            Rectangle {
                width: 320; height: 44; radius: 22; color: Qt.rgba(1,1,1,0.07)
                border.color: searchInput.activeFocus ? accent : "transparent"
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 16; anchors.rightMargin: 16
                    Image {
                        source: "icons/search.svg"; width: 18; height: 18
                        layer.enabled: true; layer.effect: MultiEffect { colorization: 1.0; colorizationColor: "#666" }
                    }
                    TextInput {
                        id: searchInput; Layout.fillWidth: true; color: "#FFF"
                        font.pixelSize: 15; verticalAlignment: Text.AlignVCenter
                        Text { text: "Radyo veya tür arayın..."; color: "#666"; font.pixelSize: 15; visible: !parent.text && !parent.activeFocus }
                        onAccepted: radio.searchStations(text)
                    }
                }
            }
        }

        GridView {
            id: discoverGrid
            Layout.fillWidth: true; Layout.fillHeight: true
            cellWidth: 220; cellHeight: 280; clip: true
            model: radio.searchResults
            
            delegate: Item {
                width: 200; height: 260
                Column {
                    anchors.centerIn: parent; spacing: 15
                    Rectangle {
                        width: 180; height: 180; radius: 12; color: "#222"; clip: true
                        Image { anchors.fill: parent; source: modelData.favicon || ""; fillMode: Image.PreserveAspectCrop }
                        
                        Rectangle {
                            anchors.fill: parent; color: Qt.rgba(0,0,0,0.5); opacity: cardMa.containsMouse ? 1 : 0
                            Behavior on opacity { NumberAnimation { duration: 200 } }
                            Image {
                                anchors.centerIn: parent; source: "icons/play.svg"
                                width: 48; height: 48
                                layer.enabled: true; layer.effect: MultiEffect { colorization: 1.0; colorizationColor: "#FFF" }
                            }
                        }
                    }
                    Column {
                        width: 180; spacing: 4
                        Text { text: modelData.name; color: "#FFF"; font.pixelSize: 15; font.weight: Font.Bold; elide: Text.ElideRight; width: 180 }
                        Text { text: modelData.tags; color: "#B3B3B3"; font.pixelSize: 12; elide: Text.ElideRight; width: 180 }
                    }
                }
                MouseArea {
                    id: cardMa; anchors.fill: parent; hoverEnabled: true
                    onClicked: radio.play(modelData.url, modelData.name, modelData.favicon)
                }
            }
            
            // Add Station Popup or Message if empty
            Text {
                anchors.centerIn: parent
                text: "Dünyanın sesini keşfetmek için arama yapın."
                color: "#666"; font.pixelSize: 16
                visible: discoverGrid.count === 0
            }
        }
    }
}
