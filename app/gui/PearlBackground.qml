import QtQuick 2.9

Canvas {
    property var colors: ["#fbfcff", "#95bbe3", "#b4abdf", "#9bd7d0"]
    property bool pearlLight: true
    onColorsChanged: requestPaint()
    onPearlLightChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onPaint: {
        if (width < 1 || height < 1) return
        var ctx = getContext("2d")
        ctx.fillStyle = colors[0]
        ctx.fillRect(0, 0, width, height)
        function wash(cx, cy, rx, ry, ink, stop) {
            ctx.save()
            ctx.translate(cx*width, cy*height)
            ctx.scale(rx*width, ry*height)
            var grad = ctx.createRadialGradient(0,0,0,0,0,1)
            grad.addColorStop(0,ink)
            grad.addColorStop(stop,"transparent")
            ctx.fillStyle = grad
            ctx.fillRect(-1,-1,2,2)
            ctx.restore()
        }
        wash(.60,1,.80,.70,colors[3],.70)
        wash(.88,.20,.60,.80,colors[2],.72)
        wash(.16,.12,.70,.90,colors[1],.70)
        var veil = ctx.createLinearGradient(0,0,0,height)
        veil.addColorStop(0,"rgba(250,252,255,.66)")
        veil.addColorStop(1,"rgba(250,252,255,.88)")
        ctx.fillStyle = veil
        ctx.fillRect(0,0,width,height)
        if (!pearlLight) return
        ctx.save()
        ctx.translate(.78*width,-.45*height)
        ctx.scale(1.35,1)
        var r=height*1.7
        var arc=ctx.createRadialGradient(0,0,0,0,0,r)
        arc.addColorStop(0,"transparent")
        arc.addColorStop(.47,"transparent")
        arc.addColorStop(.58,"rgba(173,184,237,.243)")
        arc.addColorStop(.625,"rgba(255,255,255,.75)")
        arc.addColorStop(.64,"rgba(133,188,215,.337)")
        arc.addColorStop(.70,"transparent")
        arc.addColorStop(.83,"transparent")
        arc.addColorStop(.89,"rgba(142,202,196,.259)")
        arc.addColorStop(.92,"rgba(255,255,255,.8)")
        arc.addColorStop(1,"transparent")
        ctx.fillStyle=arc
        ctx.fillRect(-r,-r,2*r,2*r)
        ctx.restore()
    }
}
