import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects

Item {
    id: libraryPage
    property var radio
    property color accent

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 40
        spacing: 30

        Text { text: "Kitaplığın"; color: "#FFF"; font.pixelSize: 32; font.weight: Font.Bold }

        ListView {
            bottomMargin: 110
            Layout.fillWidth: true; Layout.fillHeight: true
            model: radio.stations; spacing: 12; clip: true
            
            delegate: Rectangle {
                width: ListView.view ? ListView.view.width : 0; height: 80; radius: 12; color: ma.containsMouse ? Qt.rgba(1,1,1,0.05) : "transparent"
                border.color: Qt.rgba(1,1,1,0.05); border.width: 1
                
                RowLayout {
                    z: 1
                    anchors.fill: parent; anchors.leftMargin: 16; anchors.rightMargin: 20; spacing: 20
                    
                    StationLogo {
                        Layout.preferredWidth: 56; Layout.preferredHeight: 56; radius: 8
                        source: modelData.favicon || ""; name: modelData.name || ""
                    }
                    
                    Column {
                        Layout.fillWidth: true
                        Text { text: modelData.name || "Adsız İstasyon"; color: "#FFF"; font.pixelSize: 16; font.weight: Font.Bold }
                        Text { text: modelData.url; color: "#666"; font.pixelSize: 12; elide: Text.ElideRight; width: 400 }
                    }
                    
                    Button {
                        text: "Kaldır"
                        onClicked: radio.removeStation(index)
                        contentItem: Text { text: parent.text; color: "#FF5252"; font.pixelSize: 13; font.weight: Font.Bold }
                        background: null
                    }
                    
                    Rectangle {
                        width: 40; height: 40; radius: 20; color: accent; visible: ma.containsMouse || radio.currentStationUrl === modelData.url
                        Image {
                            anchors.centerIn: parent; source: "icons/play.svg"
                            width: 20; height: 20
                            layer.enabled: true; layer.effect: MultiEffect { colorization: 1.0; colorizationColor: "#FFF" }
                        }
                    }
                }
                
                MouseArea {
                    id: ma; anchors.fill: parent; hoverEnabled: true
                    onClicked: radio.playStation(modelData)
                }
            }
        }
    }
}
