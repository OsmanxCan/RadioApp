import QtQuick

// Radyo logosu; resim yoksa/yüklenemezse isminin baş harfini renkli kutuda gösterir.
Rectangle {
    id: logo
    property string source: ""
    property string name: ""
    property int fontSize: Math.max(14, width * 0.4)

    clip: true
    color: {
        var h = 0
        for (var i = 0; i < name.length; ++i)
            h = (h * 31 + name.charCodeAt(i)) % 360
        return Qt.hsla(h / 360, 0.45, 0.28, 1)
    }

    Text {
        anchors.centerIn: parent
        visible: img.status !== Image.Ready
        text: logo.name.length > 0 ? logo.name.charAt(0).toUpperCase() : "♪"
        color: "#FFFFFF"; opacity: 0.85
        font.pixelSize: logo.fontSize; font.weight: Font.Bold
    }

    Image {
        id: img
        anchors.fill: parent
        source: logo.source
        asynchronous: true
        cache: true
        fillMode: Image.PreserveAspectFit
        sourceSize.width: 256
        sourceSize.height: 256
        visible: status === Image.Ready
    }
}
