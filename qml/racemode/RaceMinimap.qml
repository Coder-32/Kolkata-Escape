import QtQuick

Rectangle {
    id: miniRoot
    width: 156
    height: 156
    radius: 78
    clip: true
    color: "#CC09111E"
    border.color: accentColor
    border.width: 2

    required property var routeMgr
    required property var focusVehicle
    required property var otherVehicle
    property color accentColor: "#EF4444"

    readonly property real viewHalfM: 280.0
    readonly property real pxPerM: (width * 0.5) / viewHalfM
    readonly property real focusE: focusVehicle ? focusVehicle.posX : 0.0
    readonly property real focusN: focusVehicle ? -focusVehicle.posZ : 0.0
    readonly property real focusYaw: focusVehicle ? focusVehicle.yawDeg : 0.0

    property int paintTick: 0
    Timer {
        interval: 60
        running: miniRoot.visible
        repeat: true
        onTriggered: {
            miniRoot.paintTick++
            overlayCanvas.requestPaint()
        }
    }

    Item {
        id: rotLayer
        anchors.fill: parent
        rotation: -miniRoot.focusYaw

        Image {
            source: miniRoot.routeMgr ? miniRoot.routeMgr.baseMapUrl : ""
            smooth: true
            cache: true
            width: 9600.0 * miniRoot.pxPerM
            height: 9600.0 * miniRoot.pxPerM
            x: (miniRoot.width * 0.5) - ((miniRoot.focusE + 4800.0) * miniRoot.pxPerM)
            y: (miniRoot.height * 0.5) - ((4800.0 - miniRoot.focusN) * miniRoot.pxPerM)
        }

        Canvas {
            id: overlayCanvas
            anchors.fill: parent
            onPaint: {
                var ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                if (!miniRoot.routeMgr) return

                var hw = width * 0.5
                var hh = height * 0.5
                var ppm = miniRoot.pxPerM
                var fe = miniRoot.focusE
                var fn = miniRoot.focusN

                function toPt(e, n) {
                    return [hw + (e - fe) * ppm, hh - (n - fn) * ppm]
                }

                // Route line
                var pts = miniRoot.routeMgr.routePoints
                if (pts && pts.length >= 2) {
                    ctx.strokeStyle = "#00F0D4"
                    ctx.lineWidth = 3.0
                    ctx.lineCap = "round"
                    ctx.lineJoin = "round"
                    ctx.beginPath()
                    var p0 = toPt(pts[0].east_m, pts[0].north_m)
                    ctx.moveTo(p0[0], p0[1])
                    for (var i = 1; i < pts.length; ++i) {
                        var pi = toPt(pts[i].east_m, pts[i].north_m)
                        ctx.lineTo(pi[0], pi[1])
                    }
                    ctx.stroke()
                }

                // JU Gate 3 Destination Marker
                var gp = toPt(miniRoot.routeMgr.destEast, miniRoot.routeMgr.destNorth)
                ctx.fillStyle = "#FACC15"
                ctx.strokeStyle = "#0F172A"
                ctx.lineWidth = 1.5
                ctx.beginPath()
                ctx.arc(gp[0], gp[1], 5.5, 0, Math.PI * 2)
                ctx.fill()
                ctx.stroke()

                // Opponent dot
                if (miniRoot.otherVehicle) {
                    var op = toPt(miniRoot.otherVehicle.posX, -miniRoot.otherVehicle.posZ)
                    ctx.fillStyle = miniRoot.otherVehicle.paintColor
                    ctx.strokeStyle = "#FFFFFF"
                    ctx.lineWidth = 1.5
                    ctx.beginPath()
                    ctx.arc(op[0], op[1], 4.8, 0, Math.PI * 2)
                    ctx.fill()
                    ctx.stroke()
                }
            }
        }
    }

    // Center focus player arrow (pointing up since heading-up)
    Canvas {
        width: 20; height: 20
        anchors.centerIn: parent
        onPaint: {
            var ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            ctx.fillStyle = miniRoot.accentColor
            ctx.strokeStyle = "#FFFFFF"
            ctx.lineWidth = 1.6
            ctx.beginPath()
            ctx.moveTo(10, 2)
            ctx.lineTo(17, 17)
            ctx.lineTo(10, 13.5)
            ctx.lineTo(3, 17)
            ctx.closePath()
            ctx.fill()
            ctx.stroke()
        }
    }

    Rectangle {
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: 5
        width: 18; height: 14; radius: 4
        color: "#CC09111E"
        Text {
            anchors.centerIn: parent
            text: "N"
            color: "#FBBF24"
            font.pixelSize: 9
            font.bold: true
            font.family: "Consolas"
        }
    }
}
