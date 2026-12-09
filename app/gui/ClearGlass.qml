import QtQuick 2.12

Rectangle {
    id: glass
    color: "#11ffffff"
    border.width: 0
    onRadiusChanged: surface.requestPaint()

    Canvas {
        id: surface
        anchors.fill: parent
        anchors.margins: -12
        onPaint: {
            var ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            var w = glass.width, h = glass.height
            if (w < 1 || h < 1) return
            function outline(x, y, w, h, r) {
                ctx.beginPath()
                ctx.roundedRect(x, y, w, h, Math.min(r, w/2), Math.min(r, h/2))
            }
            for (var i = 8; i >= 1; --i) {
                var grow = .75*i
                outline(12-grow,15-grow,w+2*grow,h+2*grow,glass.radius+grow)
                ctx.fillStyle = "rgba(0,0,0,.017)"
                ctx.fill()
            }
            outline(12,12,w,h,glass.radius)
            ctx.globalCompositeOperation = "destination-out"
            ctx.fillStyle = "#fff"
            ctx.fill()
            ctx.globalCompositeOperation = "source-over"
            var wash = ctx.createLinearGradient(0,12,0,12+h)
            wash.addColorStop(0,"rgba(255,255,255,.14)")
            wash.addColorStop(.28,"rgba(255,255,255,0)")
            wash.addColorStop(.76,"rgba(99,174,210,0)")
            wash.addColorStop(1,"rgba(99,174,210,.078)")
            ctx.fillStyle = wash
            ctx.fill()
            var rim = ctx.createLinearGradient(0,12,0,12+h)
            rim.addColorStop(0,"rgba(255,255,255,.88)")
            rim.addColorStop(.60,"rgba(255,255,255,.20)")
            rim.addColorStop(1,"rgba(255,255,255,.52)")
            ctx.strokeStyle = rim
            ctx.lineWidth = .8
            ctx.stroke()
        }
    }
}
