import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects

Item {
    id: discoverPage
    property var radio
    property color accent

    readonly property var categories: [
        { id: "tr",      label: "Türkiye Radyoları" },
        { id: "turkish", label: "Türkçe Yayınlar" },
        { id: "popular", label: "Popüler" },
        { id: "rock",    label: "Rock" }
    ]

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 40
        anchors.bottomMargin: 120
        spacing: 20

        RowLayout {
            Layout.fillWidth: true
            Text { text: "Keşfet"; color: "#FFF"; font.pixelSize: 32; font.weight: Font.Bold }
            Item { Layout.fillWidth: true }

            Rectangle {
                width: 320; height: 44; radius: 22; color: Qt.rgba(1,1,1,0.07)
                border.color: searchInput.activeFocus ? accent : "transparent"
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 16; anchors.rightMargin: 16
                    Image {
                        source: "icons/search.svg"; Layout.preferredWidth: 18; Layout.preferredHeight: 18
                        layer.enabled: true; layer.effect: MultiEffect { colorization: 1.0; colorizationColor: "#666" }
                    }
                    TextInput {
                        id: searchInput; Layout.fillWidth: true; color: "#FFF"
                        font.pixelSize: 15; verticalAlignment: Text.AlignVCenter
                        clip: true
                        Text { text: "Radyo ara..."; color: "#666"; font.pixelSize: 15; visible: !parent.text && !parent.activeFocus }
                        onAccepted: radio.searchStations(text)
                    }
                }
            }
        }

        // Kategori butonları
        Row {
            spacing: 10
            Repeater {
                model: discoverPage.categories
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool active: radio.category === modelData.id
                    width: chipText.implicitWidth + 32; height: 36; radius: 18
                    color: active ? accent : (chipMa.containsMouse ? Qt.rgba(1,1,1,0.15) : Qt.rgba(1,1,1,0.07))
                    Text {
                        id: chipText; anchors.centerIn: parent; text: modelData.label
                        color: parent.active ? "#000" : "#FFF"; font.pixelSize: 13; font.weight: Font.Bold
                    }
                    MouseArea {
                        id: chipMa; anchors.fill: parent; hoverEnabled: true
                        onClicked: { searchInput.text = ""; radio.loadCategory(modelData.id) }
                    }
                }
            }
        }

        GridView {
            id: discoverGrid
            Layout.fillWidth: true; Layout.fillHeight: true
            cellWidth: 220; cellHeight: 290; clip: true
            model: radio.searchResults
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Item {
                id: card
                required property var modelData
                width: 200; height: 270
                property bool fav: { radio.stations; return radio.isFavorite(modelData.url) }
                readonly property bool current: radio.currentStationUrl === modelData.url

                Column {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 12
                    StationLogo {
                        width: 180; height: 180; radius: 12
                        source: card.modelData.favicon; name: card.modelData.name
                        border.color: card.current ? accent : "transparent"; border.width: 2

                        Rectangle {
                            anchors.fill: parent; color: Qt.rgba(0,0,0,0.5)
                            opacity: cardMa.containsMouse ? 1 : 0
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
                        Text { text: card.modelData.name; color: card.current ? accent : "#FFF"; font.pixelSize: 15; font.weight: Font.Bold; elide: Text.ElideRight; width: 180 }
                        Text {
                            text: card.modelData.tags || card.modelData.country || ""
                            color: "#B3B3B3"; font.pixelSize: 12; elide: Text.ElideRight; width: 180
                        }
                    }
                }
                MouseArea {
                    id: cardMa; anchors.fill: parent; hoverEnabled: true
                    onClicked: radio.playStation(card.modelData)
                }

                // Kütüphaneye ekle / çıkar
                Rectangle {
                    x: 180 - 34; y: 8 + 0; width: 30; height: 30; radius: 15
                    color: Qt.rgba(0,0,0,0.6); visible: cardMa.containsMouse || favMa.containsMouse || card.fav
                    Text { anchors.centerIn: parent; text: card.fav ? "♥" : "♡"; color: card.fav ? accent : "#FFF"; font.pixelSize: 18 }
                    MouseArea { id: favMa; anchors.fill: parent; hoverEnabled: true; onClicked: radio.toggleFavorite(card.modelData) }
                }
            }

            // Boş / hata / yükleniyor mesajı
            Column {
                anchors.centerIn: parent; spacing: 12
                visible: discoverGrid.count === 0
                BusyIndicator { anchors.horizontalCenter: parent.horizontalCenter; running: radio.searching; visible: radio.searching }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: radio.searching ? "Radyolar yükleniyor..." : (radio.browseError || "Radyo bulunamadı.")
                    color: "#999"; font.pixelSize: 16
                }
                Button {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: !radio.searching
                    text: "Tekrar dene"
                    onClicked: radio.reloadCurrent()
                }
            }
        }
    }
}
