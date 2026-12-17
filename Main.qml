import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import RadioApp

Window {
    id: root
    width: 1280
    height: 720
    visible: true
    title: "RadioApp — Premium Edition"
    color: "#050505"

    // --- Design System ---
    readonly property color bgDark: "#050505"
    readonly property color bgSidebar: "#111111"
    readonly property color accentColor: "#1DB954" // Spotify Green
    readonly property color textPrimary: "#FFFFFF"
    readonly property color textSecondary: "#B3B3B3"
    readonly property color glassBg: Qt.rgba(1, 1, 1, 0.05)
    readonly property color glassBorder: Qt.rgba(1, 1, 1, 0.1)

    RadioManager { id: radio }
    UpdateChecker { id: updater }

    // Güncelleme bildirimi
    Rectangle {
        z: 99; visible: updater.updateAvailable
        width: updRow.implicitWidth + 40; height: 48; radius: 10; color: accentColor
        anchors.right: parent.right; anchors.rightMargin: 20; y: 20
        Row {
            id: updRow; anchors.centerIn: parent; spacing: 14
            Text {
                anchors.verticalCenter: parent.verticalCenter; color: "#000"; font.pixelSize: 14; font.weight: Font.Bold
                text: "Yeni sürüm var: " + updater.latestVersion + " (şu an " + updater.currentVersion + ")"
            }
            Button { text: "İndir"; onClicked: updater.openReleasePage() }
            Button { text: "Sonra"; onClicked: updater.dismiss() }
        }
    }

    // Hata bildirimi
    Rectangle {
        id: toast
        z: 100; width: toastText.implicitWidth + 40; height: 44; radius: 8; color: "#B00020"
        anchors.horizontalCenter: parent.horizontalCenter; y: 20
        opacity: 0; visible: opacity > 0
        Text { id: toastText; anchors.centerIn: parent; color: "#FFF"; font.pixelSize: 14 }
        Behavior on opacity { NumberAnimation { duration: 250 } }
        Timer { id: toastTimer; interval: 5000; onTriggered: toast.opacity = 0 }
    }
    Connections {
        target: radio
        function onErrorOccurred(message) { toastText.text = message; toast.opacity = 1; toastTimer.restart() }
    }

    // --- Background Layer ---
    Item {
        anchors.fill: parent
        
        Rectangle { anchors.fill: parent; color: bgDark }

        Image {
            id: bgImage
            anchors.fill: parent
            source: radio.albumArtUrl || radio.currentFavicon || "background.png"
            fillMode: Image.PreserveAspectCrop
            opacity: 0.3
            Behavior on source { PropertyAnimation { duration: 1200 } }
        }

        MultiEffect {
            source: bgImage
            anchors.fill: bgImage
            blurEnabled: true
            blur: 1.0
            brightness: -0.1
        }

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: "transparent" }
                GradientStop { position: 1.0; color: bgDark }
            }
        }
    }

    // --- Main Layout ---
    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Sidebar
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 260
            color: bgSidebar
            
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 24
                spacing: 32

                Text {
                    text: "RadioApp"
                    font.pixelSize: 26; font.weight: Font.Bold
                    color: textPrimary
                    Layout.bottomMargin: 20
                }

                Column {
                    Layout.fillWidth: true; spacing: 8
                    SidebarButton {
                        iconSource: "icons/search.svg"
                        text: "Keşfet"
                        active: viewStack.currentIndex === 0
                        onClicked: viewStack.currentIndex = 0
                    }
                    SidebarButton {
                        iconSource: "icons/library.svg"
                        text: "Kütüphane"
                        active: viewStack.currentIndex === 1
                        onClicked: viewStack.currentIndex = 1
                    }
                }

                Text {
                    text: "KÜTÜPHANE"
                    font.pixelSize: 11; font.weight: Font.Black
                    color: textSecondary; font.letterSpacing: 1.5
                    Layout.topMargin: 20
                }

                ListView {
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true; model: radio.stations
                    delegate: Item {
                        width: parent.width; height: 36
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.name
                            color: radio.currentStationUrl === modelData.url ? accentColor : textSecondary
                            font.pixelSize: 14; font.weight: radio.currentStationUrl === modelData.url ? Font.Bold : Font.Normal
                            elide: Text.ElideRight; width: parent.width
                        }
                        MouseArea {
                            anchors.fill: parent; hoverEnabled: true
                            onClicked: radio.playStation(modelData)
                        }
                    }
                }
            }
        }

        // Content
        StackLayout {
            id: viewStack
            Layout.fillWidth: true; Layout.fillHeight: true
            
            DiscoverPage { radio: radio; accent: accentColor }
            LibraryPage { radio: radio; accent: accentColor }
        }
    }

    // --- Bottom Bar ---
    Rectangle {
        id: playerBar
        height: 100; z: 10
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        color: "#0a0a0c" // Fully opaque black to avoid see-through clutter
        border.color: glassBorder; border.width: 1

        // Prevent clicks passing through to the list behind
        MouseArea {
            anchors.fill: parent
            onPressed: (mouse) => mouse.accepted = true
        }

        // --- Left: Current Info ---
        RowLayout {
            id: infoSection
            height: parent.height; width: 300
            anchors.left: parent.left; anchors.leftMargin: 20; spacing: 15
            StationLogo {
                Layout.preferredWidth: 64; Layout.preferredHeight: 64; radius: 6; Layout.alignment: Qt.AlignVCenter
                source: radio.albumArtUrl || radio.currentFavicon || ""
                name: radio.currentStationName
            }
            Column {
                Layout.fillWidth: true; Layout.alignment: Qt.AlignVCenter
                Text { 
                    text: (radio.songTitle && radio.songTitle.length > 0) ? radio.songTitle : (radio.currentStationName || "Hazır")
                    color: textPrimary; font.pixelSize: 15; font.weight: Font.Bold; elide: Text.ElideRight; width: 220
                }
                Text { 
                    text: (radio.songArtist && radio.songArtist.length > 0) ? radio.songArtist : (radio.currentStationName ? "Canlı Yayın" : "Yayın Bekleniyor")
                    color: textSecondary; font.pixelSize: 12; elide: Text.ElideRight; width: 220
                }
            }
        }

        // --- Center: Controls (Absolute Centering) ---
        Item {
            height: parent.height; width: 120
            anchors.horizontalCenter: parent.horizontalCenter
            Row {
                anchors.centerIn: parent; spacing: 24
                ControlIcon {
                    source: "icons/play.svg"
                    size: 32; visible: !radio.playing; onClicked: radio.togglePlay(); color: textPrimary
                }
                ControlIcon {
                    source: "icons/pause.svg"
                    size: 32; visible: radio.playing; onClicked: radio.togglePlay(); color: textPrimary
                }
            }
        }

        // --- Right: Volume & Status ---
        RowLayout {
            height: parent.height
            anchors.right: parent.right; anchors.rightMargin: 20; spacing: 20
            
            Text {
                text: radio.status
                color: textSecondary; font.pixelSize: 10; font.weight: Font.Bold
                font.capitalization: Font.AllUppercase; font.letterSpacing: 1
                Layout.alignment: Qt.AlignVCenter
            }

            Item {
                width: 40; height: 40; Layout.alignment: Qt.AlignVCenter
                ControlIcon {
                    id: volBtn
                    source: "icons/volume.svg"
                    size: 24; anchors.centerIn: parent
                    onClicked: volPopup.open()
                }
                    
                    Popup {
                        id: volPopup
                        y: -160; x: -10; width: 60; height: 180; padding: 15
                        background: Rectangle { color: "#181818"; radius: 12; border.color: glassBorder }
                        
                        Slider {
                            anchors.fill: parent; orientation: Qt.Vertical
                            from: 0; to: 1.0; value: radio.volume
                            onMoved: radio.volume = value
                            
                            background: Rectangle {
                                x: parent.leftPadding + parent.availableWidth / 2 - width / 2
                                y: parent.topPadding; width: 6; height: parent.availableHeight; radius: 3; color: "#333"
                                Rectangle {
                                    width: parent.width; height: parent.parent.visualPosition * parent.height
                                    color: accentColor; radius: 3; anchors.bottom: parent.bottom
                                }
                            }
                            handle: Rectangle {
                                x: parent.leftPadding + parent.availableWidth / 2 - width / 2
                                y: parent.topPadding + parent.visualPosition * (parent.availableHeight - height)
                                width: 16; height: 16; radius: 8; color: textPrimary
                            }
                        }
                    }
                }
        }
    }

    // --- Components ---
    component SidebarButton : Item {
        id: sb; property string iconSource; property string text; property bool active: false; signal clicked()
        width: parent.width; height: 44
        Rectangle { anchors.fill: parent; radius: 8; color: ma.containsMouse ? Qt.rgba(1,1,1,0.05) : "transparent" }
        Row {
            anchors.fill: parent; anchors.leftMargin: 12; spacing: 16
            Image {
                source: sb.iconSource; width: 22; height: 22; anchors.verticalCenter: parent.verticalCenter
                layer.enabled: true; layer.effect: MultiEffect { colorization: 1.0; colorizationColor: active ? accentColor : textSecondary }
            }
            Text {
                text: sb.text; color: active ? textPrimary : (ma.containsMouse ? textPrimary : textSecondary)
                font.pixelSize: 14; font.weight: active ? Font.Bold : Font.Medium; anchors.verticalCenter: parent.verticalCenter
            }
        }
        MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: sb.clicked() }
    }

    component ControlIcon : Item {
        id: ci; property string source; property int size: 24; property color color: textSecondary; signal clicked()
        width: size; height: size
        Image {
            anchors.fill: parent; source: ci.source; fillMode: Image.PreserveAspectFit
            layer.enabled: true; layer.effect: MultiEffect { colorization: 1.0; colorizationColor: maCi.containsMouse ? textPrimary : ci.color }
        }
        MouseArea { id: maCi; anchors.fill: parent; hoverEnabled: true; onClicked: ci.clicked() }
    }
}
