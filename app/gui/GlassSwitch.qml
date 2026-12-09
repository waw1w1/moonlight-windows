import QtQuick 2.9
import QtQuick.Controls 2.2

CheckBox {
    id: control
    property bool available: true
    visible: available
    property bool onVideo: false
    property string description: ""
    property string readout: ""
    padding: 12
    leftPadding: 16
    rightPadding: 80
    implicitHeight: Math.max(52, contentItem.implicitHeight + 24)
    contentItem: Column {
        spacing: 4
        Label {
            width: parent.width; text: control.text; font.pixelSize: 17; font.weight: Font.DemiBold
            color: control.onVideo ? "#f2f8ff" : enabled ? "#192d43" : "#748394"
            wrapMode: Text.WordWrap
        }
        Label {
            width: parent.width; text: control.description; visible: text.length > 0
            color: control.onVideo ? "#d4e4f3" : "#44596e"; font.pixelSize: 14; wrapMode: Text.WordWrap
        }
        Label {
            width: parent.width; text: control.readout; visible: text.length > 0
            color: "#225b91"; font.pixelSize: 13; wrapMode: Text.WordWrap
        }
    }
    indicator: Canvas {
        id: track
        width: 52; height: 30
        x: control.width - width - 16
        y: (control.height - height) / 2
        SpringPosition { id: slide; target: control.checked ? 1 : 0 }
        readonly property real position: slide.value
        onPositionChanged: requestPaint()
        onPaint: {
            var ctx = getContext("2d")
            var t = Math.max(0, Math.min(1, position))
            ctx.clearRect(0, 0, width, height)
            ctx.fillStyle = Qt.rgba((145 - 59*t)/255, (169 + 10*t)/255,
                                    (186 + 20*t)/255, (72 + 56*t)/255)
            ctx.beginPath()
            ctx.roundedRect(0, 0, width, height, 15, 15)
            ctx.fill()
            var rim = ctx.createLinearGradient(5.5, -5.5, 46.5, 35.5)
            rim.addColorStop(0, "rgba(255,255,255,.95)")
            rim.addColorStop(.24, "rgba(255,255,255,.26)")
            rim.addColorStop(.46, "transparent")
            rim.addColorStop(.72, "transparent")
            rim.addColorStop(1, "rgba(255,255,255,.34)")
            ctx.strokeStyle = rim
            ctx.lineWidth = 1.5
            ctx.beginPath()
            ctx.roundedRect(.75, .75, width-1.5, height-1.5, 14.25, 14.25)
            ctx.stroke()

            var stretch = 4*t*(1-t) - 5*Math.abs(position-t)
            var rx = 12 + 3*stretch, ry = 12 - 2*stretch
            var cx = Math.max(rx, Math.min(width-rx, 15+22*position))
            var x = cx-rx, y = height/2-ry
            function oval(top) {
                ctx.beginPath()
                ctx.ellipse(x, top, 2*rx, 2*ry)
            }
            oval(y+1.5)
            ctx.fillStyle = "rgba(25,45,67,.32)"
            ctx.fill()
            var gloss = ctx.createLinearGradient(x, y, cx+rx, y+2*ry)
            gloss.addColorStop(0, "white")
            gloss.addColorStop(.5, "#edf9ff")
            gloss.addColorStop(1, "#a9c8db")
            oval(y)
            ctx.fillStyle = gloss
            ctx.fill()
            ctx.strokeStyle = "rgba(255,255,255,.9)"
            ctx.lineWidth = 1
            ctx.stroke()
        }
    }
    background: ClearGlass {
        radius: 18
        color: control.onVideo ? (control.down ? "#45ffffff" : "#12ffffff") : control.down ? "#a5daeb" : control.hovered ? "#d4eaf3" : "#1affffff"
        border.width: control.onVideo ? 1 : 0
        border.color: control.activeFocus ? "#84bbd0" : control.onVideo ? "#60ffffff" : "#e0ffffff"
    }
}
