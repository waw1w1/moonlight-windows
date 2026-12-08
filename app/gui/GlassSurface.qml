import QtQuick 2.9

Rectangle {
    id: glass
    property color tint: "#11ffffff"
    property bool focused: false
    radius: 18
    color: tint

    Rectangle {
        anchors.fill: parent
        radius: glass.radius
        gradient: Gradient {
            GradientStop { position: 0; color: "#24ffffff" }
            GradientStop { position: .28; color: "transparent" }
            GradientStop { position: .76; color: "transparent" }
            GradientStop { position: 1; color: "#1463aed2" }
        }
    }
    // Draw the outer shadow and the hairline into one cached surface. Removing
    // the shadow inside the rim lets the background show through the glass.
    Canvas {
        id: edge
        anchors.fill: parent
        anchors.margins: -10
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onVisibleChanged: if (visible) requestPaint()
        Connections {
            target: glass
            function onFocusedChanged() { edge.requestPaint() }
            function onRadiusChanged() { edge.requestPaint() }
        }
        onPaint: {
            var ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            var w = glass.width, h = glass.height
            if (w < 2 || h < 2) return
            var r = Math.min(glass.radius, w/2, h/2)
            function path(x, y, width, height, radius) {
                ctx.beginPath()
                ctx.roundedRect(x, y, width, height, radius, radius)
            }
            ctx.save()
            ctx.shadowColor = "rgba(0,0,0,.12)"
            ctx.shadowOffsetY = 3
            ctx.shadowBlur = 9
            ctx.fillStyle = "white"
            path(10, 10, w, h, r)
            ctx.fill()
            ctx.restore()
            ctx.globalCompositeOperation = "destination-out"
            path(10, 10, w, h, r)
            ctx.fill()
            ctx.globalCompositeOperation = "source-over"
            var rim = ctx.createLinearGradient(0, 10, 0, 10+h)
            rim.addColorStop(0, "rgba(255,255,255,.85)")
            rim.addColorStop(.42, "rgba(255,255,255,.12)")
            rim.addColorStop(.62, "transparent")
            rim.addColorStop(1, "rgba(255,255,255,.30)")
            ctx.strokeStyle = glass.focused ? "white" : rim
            ctx.lineWidth = glass.focused ? 2 : .8
            var inset = ctx.lineWidth/2
            path(10+inset,10+inset,w-2*inset,h-2*inset,Math.max(0,r-inset))
            ctx.stroke()
        }
    }
}
