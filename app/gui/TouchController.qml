import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Window 2.12

Item {
    id: pad
    property real controlOpacity: stream.controllerOpacity() / 100
    property bool compact: stream.compactController()
    property bool showGuide: stream.controllerGuide()
    property bool swapFaces: stream.inputOptions().swapFaces
    property bool editing: false
    property int selected: 0
    property bool sizing: false
    property var history: []
    property real guideX: -1
    property real guideY: -1
    function snapAxis(button, start, length, horizontal) {
        var extent = horizontal ? width : height
        var lines = [0, extent / 2, extent]
        for (var i = 0; i < buttons.count; ++i) {
            var other = buttons.itemAt(i)
            if (!other || !other.visible || other === button) continue
            var origin = horizontal ? other.x : other.y
            var size = horizontal ? other.width : other.height
            lines.push(origin, origin + size / 2, origin + size)
        }
        var distance = 7, offset = 0, guide = -1
        for (var edge = 0; edge < 3; ++edge) {
            var point = start + edge * length / 2
            for (var j = 0; j < lines.length; ++j) {
                var gap = lines[j] - point
                if (Math.abs(gap) < distance) {
                    distance = Math.abs(gap)
                    offset = gap
                    guide = lines[j]
                }
            }
        }
        var position = Math.max(0, Math.min(extent - length, start + offset))
        return [position, Math.abs(position - start - offset) < 1 ? guide : -1]
    }
    function moveButton(b, x, y, align) {
        if (width <= 0 || height <= 0) return
        x = Math.max(0, Math.min(width - b.width, x))
        y = Math.max(0, Math.min(height - b.height, y))
        if (align) {
            var ax = snapAxis(b, x, b.width, true)
            var ay = snapAxis(b, y, b.height, false)
            x = ax[0]; guideX = ax[1]
            y = ay[0]; guideY = ay[1]
        }
        b.cx = (x + b.width / 2) / width
        b.cy = (y + b.height / 2) / height
    }
    function scaleButton(b, w, h, factor) {
        var minimum = Math.max(Math.min(24,width) / w, Math.min(24,height) / h)
        var maximum = Math.min(width / w, height / h)
        factor = Math.max(Math.min(minimum,maximum), Math.min(maximum,factor))
        b.size = w * factor
        b.verticalSize = h * factor
    }
    function snapshot() {
        var list = []
        for (var i = 0; i < buttons.count; i++) {
            var b = buttons.itemAt(i)
            list.push([b.cx,b.cy,b.size,b.verticalSize])
        }
        history = history.slice(-39).concat([list])
    }
    function restore(values) {
        for (var i = 0; i < buttons.count; i++) {
            var b = buttons.itemAt(i)
            b.cx = values[i][0]; b.cy = values[i][1]; b.size = values[i][2]; b.verticalSize = values[i][3] || values[i][2]
        }
        updateMask()
    }
    function undo() { if (history.length) { restore(history[history.length-1]); history = history.slice(0,-1) } }
    function cancel() {
        for (var i = 0; i < buttons.count; ++i) buttons.itemAt(i).bindLayout()
        editing = false
    }
    function navigate(action) {
        var b = buttons.itemAt(selected)
        switch(action) {
        case "next": selectRelative(1); break
        case "previous": selectRelative(-1); break
        case "mode": sizing = !sizing; break
        case "save": finish(); break
        case "cancel": cancel(); break
        case "undo": undo(); break
        default:
            snapshot()
            var dx = action==="left" ? -1 : action==="right" ? 1 : 0
            var dy = action==="up" ? -1 : action==="down" ? 1 : 0
            if (sizing) {
                var w = b.width, h = b.height
                b.size = Math.max(Math.min(24,width), Math.min(width,w+4*dx))
                b.verticalSize = Math.max(Math.min(24,height), Math.min(height,h+4*dy))
            } else moveButton(b,b.x+dx*4,b.y+dy*4,false)
            updateMask()
        }
    }
    property var saved: stream.controllerLayout()
    // Android defines the default controls on a 128 by 72 grid. Right-hand
    // controls stay anchored to the right edge on wider and narrower hosts.
    property var defaults: [
        ["dpad","",4,41,30,30,false], ["a","A",106,21,10,10,true],
        ["b","B",116,11,10,10,true], ["x","X",96,11,10,10,true], ["y","Y",106,1,10,10,true],
        ["lefttrigger","LT",1,31,12,9,false], ["righttrigger","RT",115,31,12,9,true],
        ["leftshoulder","LB",24,31,12,9,false], ["rightshoulder","RB",92,31,12,9,true],
        ["left","L",6,4,26,26,false], ["right","R",98,42,26,26,true],
        ["back","Back",34,64,12,7,false], ["start","Start",83,64,12,7,true],
        ["leftstick","L3",1,60,12,9,false], ["rightstick","R3",115,60,12,9,true],
        ["guide","Guide",49,64,12,7,true]
    ]
    function defaultRect(d) {
        var widthPx = Math.max(1,width), heightPx = Math.max(1,height)
        var scale = heightPx / 72
        var w = Math.min(widthPx,d[4]*scale), h = Math.min(heightPx,d[5]*scale)
        var x = d[2]*scale + (d[6] ? widthPx - heightPx*16/9 : 0)
        if (d[0] === "guide") {
            var backEnd = 46*scale, startX = widthPx - 45*scale
            if (x < backEnd && x+w > 34*scale && startX-backEnd >= w)
                x = (backEnd + startX - w)/2
        }
        return [(Math.max(0, Math.min(widthPx-w,x)) + w/2)/widthPx,
                (Math.min(heightPx-h,d[3]*scale)+h/2)/heightPx,w,h]
    }
    function selectRelative(step) {
        for (var i = 0; i < buttons.count; ++i) {
            selected = (selected + step + buttons.count) % buttons.count
            if (buttons.itemAt(selected).visible) break
        }
    }
    function updateMask() {
        if (editing) { stream.controllerMask([Qt.rect(0,0,width,height)]); return }
        var rects = []
        for (var i = 0; i < buttons.count; i++) {
            var b = buttons.itemAt(i)
            if (b && b.visible) rects.push(Qt.rect(b.x, b.y, b.width, b.height))
        }
        stream.controllerMask(rects)
    }
    function finish() {
        var layout = {}
        for (var i = 0; i < buttons.count; i++) {
            var b = buttons.itemAt(i)
            var rect = [b.cx, b.cy, b.size, b.verticalSize]
            var baseline = defaultRect(defaults[i])
            if (rect.some(function(value, axis) { return Math.abs(value-baseline[axis]) > 0.00001 }))
                layout[b.name] = rect
        }
        saved = layout
        stream.saveControllerLayout(layout)
        for (var j = 0; j < buttons.count; ++j) buttons.itemAt(j).bindLayout()
        editing = false
    }
    onEditingChanged: { if (editing && buttons.itemAt(selected) && !buttons.itemAt(selected).visible) selectRelative(1); guideX = guideY = -1; history = []; Qt.callLater(updateMask) }
    onWidthChanged: Qt.callLater(updateMask)
    onHeightChanged: Qt.callLater(updateMask)
    Component.onCompleted: Qt.callLater(updateMask)
    Canvas {
        anchors.fill: parent; visible: editing
        onVisibleChanged: if (visible) requestPaint()
        onPaint: {
            var ctx = getContext("2d")
            ctx.fillStyle = "#a304060b"; ctx.clearRect(0,0,width,height); ctx.fillRect(0,0,width,height)
            ctx.strokeStyle = "rgba(255,255,255,.10)"; ctx.lineWidth = 1; ctx.beginPath()
            for (var x=24; x<width; x+=24) { ctx.moveTo(x,0); ctx.lineTo(x,height) }
            for (var y=24; y<height; y+=24) { ctx.moveTo(0,y); ctx.lineTo(width,y) }
            ctx.stroke()
        }
    }
    Repeater {
        id: buttons
        model: pad.defaults
        Rectangle {
            id: button
            opacity: pad.editing ? 1.0 : pad.controlOpacity
            property string name: modelData[0]
            property var layout: pad.saved[name] || pad.defaultRect(modelData)
            property real cx: layout[0]
            property real cy: layout[1]
            property real size: layout[2]
            property real verticalSize: layout[3] || layout[2]
            function bindLayout() {
                cx = Qt.binding(function() { return layout[0] })
                cy = Qt.binding(function() { return layout[1] })
                size = Qt.binding(function() { return layout[2] })
                verticalSize = Qt.binding(function() { return layout[3] || layout[2] })
            }
            property bool stick: name === "left" || name === "right"
            visible: name === "guide" ? pad.showGuide : pad.compact === (name === "leftstick" || name === "rightstick")
            onVisibleChanged: { if (!visible && active) send(Qt.point(0,0),false); Qt.callLater(pad.updateMask) }
            property bool active: false
            x: Math.max(0,Math.min(pad.width-width,cx*pad.width-width/2))
            y: Math.max(0,Math.min(pad.height-height,cy*pad.height-height/2))
            width: Math.min(size, pad.width); height: Math.min(verticalSize,pad.height); radius: Math.min(width,height) / 2
            color: active ? "#aa568eae" : "#66233246"
            border.color: editing && index === selected ? "#ffca54" : editing ? "#ffe6b2" : "#bbf2f8ff"
            readonly property var directions: ["dpleft","dpright","dpup","dpdown"]
            property int directionMask: 0
            property double lastPress: 0
            property bool stickClick: false
            property bool pastDeadZone: false
            Text {
                anchors.centerIn: parent; color: "white"; font.bold: true
                text: name === "dpad" ? "▲\n◀     ▶\n▼" :
                      pad.swapFaces && ["a","b","x","y"].indexOf(name) >= 0 ?
                          ({a:"B",b:"A",x:"Y",y:"X"})[name] : modelData[1]
                horizontalAlignment: Text.AlignHCenter
            }
            function send(point, down) {
                var now = Date.now()
                if (name === "dpad") {
                    var mask = down ? ((point.x < width*.33 ? 1 : point.x > width*.66 ? 2 : 0) |
                                       (point.y < height*.33 ? 4 : point.y > height*.66 ? 8 : 0)) : 0
                    for (var i=0; i<directions.length; ++i)
                        if ((mask ^ directionMask) & (1 << i))
                            stream.controllerInput(directions[i], !!(mask & (1 << i)), 0, 0)
                    active = down; directionMask = mask; return
                }
                if (stick && down && !active) {
                    stickClick = now-lastPress <= 350
                    if (stickClick) stream.controllerInput(name+"stick",true,0,0)
                    lastPress = now
                    pastDeadZone = false
                }
                if (stick && !down && stickClick) {
                    stream.controllerInput(name+"stick",false,0,0); stickClick=false
                }
                active = down
                var ax = down ? Math.max(-1,Math.min(1,(point.x-width/2)/(width/2))) : 0
                var ay = down ? Math.max(-1,Math.min(1,(point.y-height/2)/(height/2))) : 0
                if (stick && down) {
                    var magnitude = Math.sqrt(ax*ax + ay*ay)
                    pastDeadZone = pastDeadZone || magnitude > .3 || now-lastPress > 150
                    if (!pastDeadZone) ax = ay = 0
                    else if (magnitude > 1) { ax /= magnitude; ay /= magnitude }
                }
                stream.controllerInput(name, down, ax, ay)
            }
            MultiPointTouchArea {
                anchors.fill: parent; enabled: !editing; maximumTouchPoints: 1
                onPressed: button.send(touchPoints[0], true)
                onUpdated: button.send(touchPoints[0], true)
                onReleased: button.send(Qt.point(0,0), false)
                onCanceled: if (button.active) button.send(Qt.point(0,0), false)
            }
        }
    }
    function overlapping(point) {
        var candidates = []
        for (var i = buttons.count - 1; i >= 0; --i) {
            var b = buttons.itemAt(i)
            var halfW = Math.max(48,b.width)/2, halfH = Math.max(48,b.height)/2
            if (b.visible && Math.abs(point.x-b.x-b.width/2) <= halfW &&
                             Math.abs(point.y-b.y-b.height/2) <= halfH) candidates.push(i)
        }
        return candidates
    }
    MultiPointTouchArea {
        id: editorGesture
        anchors.fill: parent; enabled: editing; maximumTouchPoints: 2
        touchPoints: [TouchPoint { id: firstFinger }, TouchPoint { id: secondFinger }]
        function activePoints() {
            return [firstFinger, secondFinger].filter(function(finger) { return finger.pressed })
        }
        property var control: null
        property var hits: []
        property bool cycle: false
        property bool moved: false
        property bool pinched: false
        property point origin
        property point initialCenter
        property real startWidth
        property real startHeight
        property real firstSpan: 0
        property point firstMidpoint
        function begin(point) {
            hits = overlapping(point)
            var previous = selected
            if (hits.length && hits.indexOf(previous) < 0) selected = hits[0]
            control = buttons.itemAt(selected)
            if (!control || !control.visible) { control = null; return }
            origin = Qt.point(point.x, point.y)
            initialCenter = Qt.point(control.x+control.width/2, control.y+control.height/2)
            cycle = hits.length > 1 && selected === previous
            moved = pinched = false; firstSpan = 0
            startWidth = control.width; startHeight = control.height
        }
        onPressed: {
            if (!control) begin(touchPoints[0])
            if (activePoints().length === 2) updatePoints(activePoints())
        }
        onUpdated: updatePoints(activePoints())
        function updatePoints(touchPoints) {
            if (!control || !touchPoints.length) return
            var p = touchPoints[0]
            var dx = p.x-origin.x, dy = p.y-origin.y
            var scale = 1
            if (touchPoints.length > 1) {
                var q = touchPoints[1]
                var midpoint = Qt.point((p.x+q.x)/2,(p.y+q.y)/2)
                var span = Math.hypot(p.x-q.x,p.y-q.y)
                if (!pinched) {
                    pinched = true; firstMidpoint = midpoint; firstSpan = Math.max(1,span)
                    initialCenter = Qt.point(control.x+control.width/2,control.y+control.height/2)
                    startWidth = control.width; startHeight = control.height
                }
                dx = midpoint.x-firstMidpoint.x; dy = midpoint.y-firstMidpoint.y
                scale = span/firstSpan
            } else if (pinched) return
            else if (sizing) { scale += 2*(dx+dy)/(startWidth+startHeight) }
            if (!moved && !pinched && Math.hypot(dx,dy) <= 3) return
            if (!moved) snapshot()
            moved = true
            if (sizing || pinched) scaleButton(control,startWidth,startHeight,scale)
            if (sizing && !pinched) dx = dy = 0
            moveButton(control,initialCenter.x+dx-control.width/2,initialCenter.y+dy-control.height/2, !sizing && !pinched)
        }
        onReleased: {
            if (activePoints().length) return
            if (!moved && cycle) selected = hits[(hits.indexOf(selected)+1)%hits.length]
            guideX = guideY = -1; control = null
        }
        onCanceled: { guideX = guideY = -1; control = null }
    }
    MouseArea {
        anchors.fill: parent; enabled: editing; acceptedButtons: Qt.NoButton
        onWheel: {
            var hits = overlapping(Qt.point(wheel.x,wheel.y))
            if (!hits.length) { wheel.accepted = false; return }
            selected = hits.indexOf(selected)>=0 ? selected : hits[0]
            var b = buttons.itemAt(selected)
            snapshot(); scaleButton(b,b.width,b.height,Math.pow(1.1,wheel.angleDelta.y/120))
        }
    }
    Rectangle { visible: editing && guideX >= 0; x: guideX; width: 1; height: parent.height; color: "#84d2e6" }
    Rectangle { visible: editing && guideY >= 0; y: guideY; width: parent.width; height: 1; color: "#84d2e6" }
    Flow {
        id: tools
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(510, pad.width - 16)
        y: 12; spacing: 4
        visible: editing
        Button { text: qsTr("Move"); highlighted: !sizing; onClicked: sizing = false }
        Button { text: qsTr("Resize"); highlighted: sizing; onClicked: sizing = true }
        Button { text: qsTr("Undo"); enabled: history.length > 0; onClicked: undo() }
        Button { text: qsTr("Defaults"); onClicked: { snapshot(); restore(defaults.map(function(d) { return defaultRect(d) })) } }
        Button { text: qsTr("Cancel"); onClicked: cancel() }
        Button { text: qsTr("Save"); onClicked: finish() }
    }
}
