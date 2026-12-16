import QtQuick 2.9

// Render the soft gradients once. Window resizes only scale the texture.
Item {
    id: backdrop
    Canvas {
        width: 512
        height: 288
        transform: Scale {
            xScale: backdrop.width / 512
            yScale: backdrop.height / 288
        }
        onPaint: {
            var c = getContext("2d")
            var w = width, h = height
            if (w <= 0 || h <= 0) return
            c.fillStyle = "#fafcff"
            c.fillRect(0, 0, w, h)
            function wash(x, y, rx, ry, tone) {
                c.save()
                c.translate(x*w, y*h)
                c.scale(rx*w, ry*h)
                var g = c.createRadialGradient(0, 0, 0, 0, 0, 1)
                g.addColorStop(0, tone)
                g.addColorStop(1, "transparent")
                c.fillStyle = g
                c.fillRect(-1, -1, 2, 2)
                c.restore()
            }
            wash(.60, 1, .80, .70, "#9bd7d0")
            wash(.88, .20, .60, .80, "#b4abdf")
            wash(.16, .12, .70, .90, "#95bbe3")
            var pearl = c.createLinearGradient(0,0,0,h)
            pearl.addColorStop(0,"rgba(250,252,255,.66)")
            pearl.addColorStop(1,"rgba(250,252,255,.88)")
            c.fillStyle = pearl
            c.fillRect(0,0,w,h)
            c.save()
            c.translate(.78*w, -.45*h)
            c.scale(1.35, 1)
            var r = h*1.7
            var arc = c.createRadialGradient(0, 0, 0, 0, 0, r)
            arc.addColorStop(0, "transparent")
            arc.addColorStop(.47, "transparent")
            arc.addColorStop(.58, "rgba(173,184,237,.24)")
            arc.addColorStop(.625, "rgba(255,255,255,.75)")
            arc.addColorStop(.64, "rgba(133,188,215,.34)")
            arc.addColorStop(.70, "transparent")
            arc.addColorStop(.83, "transparent")
            arc.addColorStop(.89, "rgba(142,202,196,.26)")
            arc.addColorStop(.92, "rgba(255,255,255,.8)")
            arc.addColorStop(1, "transparent")
            c.fillStyle = arc
            c.fillRect(-r, -r, 2*r, 2*r)
            c.restore()
        }
    }
}
