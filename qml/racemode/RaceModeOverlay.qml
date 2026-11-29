import QtQuick

Item {
    id: overlayRoot
    anchors.fill: parent
    visible: raceMgr !== null && raceMgr.active
    enabled: visible

    readonly property var raceMgr: (typeof raceManager !== "undefined") ? raceManager : null
    readonly property int raceState: raceMgr ? raceMgr.state : 0

    // High-precision per-frame tick driving 120 Hz dual-car simulation
    FrameAnimation {
        running: overlayRoot.visible && (overlayRoot.raceState === 2 || overlayRoot.raceState === 3)
        onTriggered: {
            if (overlayRoot.raceMgr) {
                overlayRoot.raceMgr.tick(frameTime)
            }
        }
    }

    SplitScreenView {
        visible: overlayRoot.raceState >= 2
        raceMgr: overlayRoot.raceMgr
    }

    RaceSetup {
        visible: overlayRoot.raceState === 1
        enabled: visible
        raceMgr: overlayRoot.raceMgr
    }

    RaceResults {
        visible: overlayRoot.raceState === 5
        enabled: visible
        raceMgr: overlayRoot.raceMgr
    }
}
