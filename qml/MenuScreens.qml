import QtQuick
import QtQuick.Controls

Item {
    id: menuRoot
    anchors.fill: parent
    z: 500
    visible: blocksGameplay
    enabled: blocksGameplay
    focus: false

    component MenuBtn : Button {
        property string soundType: "menu_select"
        focusPolicy: Qt.NoFocus
        focus: false
        onPressed: if (menuRoot.gameMgr) menuRoot.gameMgr.emitMenuSound(soundType)
        onHoveredChanged: if (hovered && menuRoot.gameMgr) menuRoot.gameMgr.emitMenuSound("menu_move")
    }
    component MenuSlider : Slider {
        focusPolicy: Qt.NoFocus
        focus: false
        onPositionChanged: if (pressed && menuRoot.gameMgr) menuRoot.gameMgr.emitMenuSound("menu_slider")
    }
    component MenuCheckBox : CheckBox {
        focusPolicy: Qt.NoFocus
        focus: false
        onCheckStateChanged: if (menuRoot.gameMgr) menuRoot.gameMgr.emitMenuSound("menu_select")
    }

    required property var gameMgr
    required property var cinePlayer
    required property var storySlideCtrl
    required property var incidentCtrl
    required property bool galleryMode
    required property bool carViewerMode

    property string subScreen: "main" // "main", "story", "new_slot", "difficulty", "explore", "settings", "controls"
    property int selectedMainIdx: 0
    property int pendingSlot: 1
    property bool showOverwriteConfirm: false
    property bool showExitConfirm: false
    property bool settingsFromPause: false
    property real sweepX: -0.2

    // Briefing screen state
    property int briefingChars: 0
    property int briefingArtIdx: 0
    property bool briefingFadingOut: false
    readonly property string briefingFullText:
        "Kolkata, an ordinary morning. At Jadavpur University the first classes are about to begin. " +
        "Then the sky splits. Portals open over the city, ships pour through, and the ground begins to break. " +
        "You have a car, a city that is coming apart, and people who need you. Rescue them. Find the way out. Escape the city."

    readonly property bool raceEnabled: typeof raceManager !== "undefined" && raceManager !== null
    readonly property bool inRaceMode: raceEnabled && raceManager.active
    readonly property int gameState: gameMgr ? gameMgr.state : 0
    readonly property int introPhase: gameMgr ? gameMgr.introPhase : 0
    readonly property bool inMenu: gameState === 0
    readonly property bool inSlides: gameState === 2 && introPhase === 0
    readonly property bool inBaking: gameState === 2 && introPhase === 1
    readonly property bool inIncident: gameState === 2 && introPhase === 2
    readonly property bool inBriefing: gameState === 2 && introPhase === 3
    readonly property bool inPaused: gameState === 4
    readonly property bool inGameOver: gameState === 7
    readonly property bool blocksGameplay: (inMenu || inSlides || inBaking || inIncident || inBriefing || inPaused || inGameOver) && !galleryMode && !carViewerMode && !inRaceMode

    function formatPlayTime(sec) {
        var s = Math.max(0, Math.floor(sec))
        var m = Math.floor(s / 60)
        var r = s % 60
        return m + ":" + (r < 10 ? "0" + r : r)
    }

    function openSettings(fromPause) {
        settingsFromPause = fromPause
        subScreen = "settings"
    }

    function handleMenuKey(key) {
        if (inMenu && subScreen === "main") {
            var count = menuRoot.raceEnabled ? 5 : 4
            if (key === Qt.Key_Up || key === Qt.Key_W) {
                selectedMainIdx = (selectedMainIdx + count - 1) % count
                gameMgr.emitMenuSound("menu_move")
                return true
            }
            if (key === Qt.Key_Down || key === Qt.Key_S) {
                selectedMainIdx = (selectedMainIdx + 1) % count
                gameMgr.emitMenuSound("menu_move")
                return true
            }
            if (key === Qt.Key_Return || key === Qt.Key_Enter || key === Qt.Key_Space) {
                gameMgr.emitMenuSound("menu_select")
                if (menuRoot.raceEnabled) {
                    if (selectedMainIdx === 0) subScreen = "story"
                    else if (selectedMainIdx === 1) subScreen = "explore"
                    else if (selectedMainIdx === 2) raceManager.openSetup()
                    else if (selectedMainIdx === 3) openSettings(false)
                    else Qt.quit()
                } else {
                    if (selectedMainIdx === 0) subScreen = "story"
                    else if (selectedMainIdx === 1) subScreen = "explore"
                    else if (selectedMainIdx === 2) openSettings(false)
                    else Qt.quit()
                }
                return true
            }
        }
        if (key === Qt.Key_Escape) {
            gameMgr.emitMenuSound("menu_back")
            if (subScreen === "controls") { subScreen = "settings"; return true }
            if (subScreen === "settings") {
                subScreen = "main"
                if (settingsFromPause) return true
                return true
            }
            if (subScreen === "difficulty") { subScreen = "new_slot"; return true }
            if (subScreen === "new_slot") { subScreen = "story"; showOverwriteConfirm = false; return true }
            if (subScreen === "story" || subScreen === "explore") { subScreen = "main"; return true }
            if (inPaused) {
                if (showExitConfirm) { showExitConfirm = false; return true }
                gameMgr.resumeGame()
                return true
            }
        }
        return false
    }

    onInBriefingChanged: {
        if (inBriefing) {
            briefingChars = 0
            briefingArtIdx = 0
        }
    }

    Timer {
        interval: 28
        running: menuRoot.inBriefing
        repeat: true
        onTriggered: {
            if (menuRoot.briefingChars < menuRoot.briefingFullText.length) {
                menuRoot.briefingChars += 1
            }
        }
    }

    Timer {
        interval: 5500
        running: menuRoot.inBriefing && menuRoot.gameMgr && menuRoot.gameMgr.briefingArtUrls.length > 1
        repeat: true
        onTriggered: {
            menuRoot.briefingArtIdx = (menuRoot.briefingArtIdx + 1) % menuRoot.gameMgr.briefingArtUrls.length
        }
    }

    NumberAnimation on sweepX {
        from: -0.25; to: 1.25; duration: 3600; loops: Animation.Infinite
        running: menuRoot.inMenu && !menuRoot.galleryMode && !menuRoot.carViewerMode
    }

    // Smooth full-screen edge-to-edge vignette + left contrast scrim (no hard panel edges at any resolution)
    Canvas {
        id: menuVignetteCanvas
        anchors.fill: parent
        visible: menuRoot.inMenu && !menuRoot.galleryMode && !menuRoot.carViewerMode
        enabled: false
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onVisibleChanged: if (visible) requestPaint()
        onPaint: {
            var ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            // Soft left-side horizontal scrim for title & buttons fading completely to 0 alpha
            var hg = ctx.createLinearGradient(0, 0, width * 0.72, 0)
            hg.addColorStop(0.0, "rgba(5, 9, 18, 0.84)")
            hg.addColorStop(0.42, "rgba(6, 11, 22, 0.56)")
            hg.addColorStop(0.75, "rgba(6, 11, 22, 0.14)")
            hg.addColorStop(1.0, "rgba(6, 11, 22, 0.0)")
            ctx.fillStyle = hg
            ctx.fillRect(0, 0, width, height)

            // Smooth full-screen radial vignette centered over the right 3D campus
            var cx = width * 0.62
            var cy = height * 0.48
            var rad = Math.hypot(width, height) * 0.68
            var rg = ctx.createRadialGradient(cx, cy, rad * 0.22, cx, cy, rad)
            rg.addColorStop(0.0, "rgba(5, 9, 18, 0.0)")
            rg.addColorStop(0.65, "rgba(5, 9, 18, 0.22)")
            rg.addColorStop(1.0, "rgba(4, 7, 15, 0.72)")
            ctx.fillStyle = rg
            ctx.fillRect(0, 0, width, height)
        }
    }

    // =========================================================================
    // 1. MAIN MENU
    // =========================================================================
    Item {
        anchors.fill: parent
        visible: menuRoot.inMenu && menuRoot.subScreen === "main" && !menuRoot.galleryMode && !menuRoot.carViewerMode
        enabled: visible

        Column {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 72
            spacing: 14

            // Animated pulsing title with light sweep
            Item {
                width: 520
                height: 92

                Text {
                    id: titleText
                    text: "LAST ROAD OUT"
                    color: "#F8FAFC"
                    font.pixelSize: 52
                    font.bold: true
                    font.letterSpacing: 4
                    font.family: "Consolas"
                    style: Text.Outline
                    styleColor: "#F59E0B"

                    SequentialAnimation on opacity {
                        loops: Animation.Infinite
                        running: menuRoot.inMenu && !(menuRoot.gameMgr && menuRoot.gameMgr.reduceMotion)
                        NumberAnimation { from: 0.88; to: 1.0; duration: 1500; easing.type: Easing.InOutSine }
                        NumberAnimation { from: 1.0; to: 0.88; duration: 1500; easing.type: Easing.InOutSine }
                    }
                }

                // Subtle moving light sweep bar across title
                Rectangle {
                    width: 90
                    height: 64
                    y: 4
                    x: Math.max(-40, Math.min(460, menuRoot.sweepX * 480))
                    visible: !(menuRoot.gameMgr && menuRoot.gameMgr.reduceMotion)
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "#00FFFFFF" }
                        GradientStop { position: 0.5; color: "#44FFE08A" }
                        GradientStop { position: 1.0; color: "#00FFFFFF" }
                    }
                }

                Text {
                    y: 62
                    text: "Escape the city."
                    color: "#FBBF24"
                    font.pixelSize: 18
                    font.italic: true
                    font.letterSpacing: 1.5
                    font.family: "Consolas"
                }
            }

            Item { width: 1; height: 18 }

            Repeater {
                model: menuRoot.raceEnabled
                       ? [
                           { id: "story",   label: "Story Mode",       sub: "Continue or start a new campaign" },
                           { id: "explore", label: "Explore Map",      sub: "Free-fly & sandbox driving across Kolkata" },
                           { id: "race",    label: "Street Race (2P)", sub: "Local 2-Player Split-Screen to JU Gate 3" },
                           { id: "settings",label: "Settings",         sub: "Graphics, FOV, audio & accessibility" },
                           { id: "quit",    label: "Quit",             sub: "Exit to desktop" }
                         ]
                       : [
                           { id: "story",   label: "Story Mode",  sub: "Continue or start a new campaign" },
                           { id: "explore", label: "Explore Map", sub: "Free-fly & sandbox driving across Kolkata" },
                           { id: "settings",label: "Settings",    sub: "Graphics, FOV, audio & accessibility" },
                           { id: "quit",    label: "Quit",        sub: "Exit to desktop" }
                         ]
                delegate: Rectangle {
                    id: btnRect
                    property bool hovered: btnArea.containsMouse || menuRoot.selectedMainIdx === index
                    width: 340
                    height: 54
                    radius: 8
                    color: hovered ? "#CC17253D" : "#990B1220"
                    border.color: hovered ? "#FBBF24" : "#334155"
                    border.width: hovered ? 2 : 1
                    scale: hovered ? 1.03 : 1.0
                    x: hovered ? 12 : 0

                    Behavior on x { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }
                    Behavior on scale { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: 18
                        spacing: 2
                        Text {
                            text: modelData.label
                            color: btnRect.hovered ? "#FBBF24" : "#F8FAFC"
                            font.pixelSize: 17
                            font.bold: true
                            font.family: "Consolas"
                        }
                        Text {
                            text: modelData.sub
                            color: "#94A3B8"
                            font.pixelSize: 10
                            font.family: "Consolas"
                        }
                    }

                    MouseArea {
                        id: btnArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onEntered: {
                            if (menuRoot.selectedMainIdx !== index) {
                                menuRoot.selectedMainIdx = index
                                menuRoot.gameMgr.emitMenuSound("menu_move")
                            }
                        }
                        onClicked: {
                            menuRoot.gameMgr.emitMenuSound("menu_select")
                            if (modelData.id === "story") menuRoot.subScreen = "story"
                            else if (modelData.id === "explore") menuRoot.subScreen = "explore"
                            else if (modelData.id === "race" && menuRoot.raceEnabled) raceManager.openSetup()
                            else if (modelData.id === "settings") menuRoot.openSettings(false)
                            else Qt.quit()
                        }
                    }
                }
            }
        }

        // Bottom metadata
        Text {
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: 24
            text: "Arrows / Mouse: Navigate  |  Enter: Select  |  F17: Replay Intro  |  " + (menuRoot.gameMgr ? menuRoot.gameMgr.versionString : "v0.5.0")
            color: "#94A3B8"
            font.pixelSize: 11
            font.family: "Consolas"
        }
    }

    // =========================================================================
    // 2. STORY MODE SUBMENU (Continue / New Game / Slots / Difficulty)
    // =========================================================================
    Rectangle {
        visible: menuRoot.inMenu && (menuRoot.subScreen === "story" || menuRoot.subScreen === "new_slot" || menuRoot.subScreen === "difficulty")
        enabled: visible
        anchors.centerIn: parent
        width: 720
        height: 490
        radius: 14
        color: "#EC09111E"
        border.color: "#FBBF24"
        border.width: 2

        Column {
            anchors.fill: parent
            anchors.margins: 26
            spacing: 14

            Row {
                width: parent.width
                spacing: 16
                Text {
                    text: menuRoot.subScreen === "story"
                          ? "STORY MODE — CONTINUE OR NEW GAME"
                          : (menuRoot.subScreen === "new_slot" ? "SELECT SAVE SLOT FOR NEW GAME" : "SELECT DIFFICULTY")
                    color: "#FBBF24"
                    font.pixelSize: 18
                    font.bold: true
                    font.family: "Consolas"
                }
            }

            // Story Mode: Continue slots + New Game button
            Column {
                visible: menuRoot.subScreen === "story"
                width: parent.width
                spacing: 10

                Text {
                    text: menuRoot.gameMgr && menuRoot.gameMgr.hasAnySave
                          ? "Continue Saved Campaign (Click a slot):"
                          : "No saved campaigns yet — start a New Game below."
                    color: "#CBD5E1"
                    font.pixelSize: 12
                    font.family: "Consolas"
                }

                Repeater {
                    model: menuRoot.gameMgr ? menuRoot.gameMgr.saveSlots : []
                    delegate: Rectangle {
                        width: 668
                        height: 86
                        radius: 8
                        color: modelData.exists ? (contMa.containsMouse ? "#1E2E4A" : "#121C2E") : "#0D131F"
                        border.color: modelData.exists ? (contMa.containsMouse ? "#38BDF8" : "#334155") : "#1E293B"
                        opacity: modelData.exists ? 1.0 : 0.55

                        Row {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 14

                            Rectangle {
                                width: 112; height: 64; radius: 6; color: "#0B1220"; border.color: "#334155"; clip: true
                                Image {
                                    anchors.fill: parent
                                    source: modelData.thumbnailUrl || ""
                                    fillMode: Image.PreserveAspectCrop
                                    visible: source !== ""
                                }
                                Text {
                                    anchors.centerIn: parent
                                    visible: !modelData.thumbnailUrl
                                    text: modelData.exists ? ("SLOT " + modelData.slot) : "EMPTY"
                                    color: "#64748B"
                                    font.pixelSize: 11
                                    font.family: "Consolas"
                                }
                            }

                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 4
                                Text {
                                    text: "Slot " + modelData.slot + " — " + modelData.act + (modelData.exists ? (" (" + modelData.missionTitle + ")") : "")
                                    color: modelData.exists ? "#F8FAFC" : "#64748B"
                                    font.pixelSize: 14
                                    font.bold: true
                                    font.family: "Consolas"
                                }
                                Text {
                                    text: modelData.exists
                                          ? ("Difficulty: " + modelData.difficultyLabel + "  |  HP: " + Math.round(modelData.health) + "%  |  Time: " + menuRoot.formatPlayTime(modelData.playTimeSec) + "  |  " + modelData.timestamp)
                                          : "No save file in saves/"
                                    color: "#94A3B8"
                                    font.pixelSize: 11
                                    font.family: "Consolas"
                                }
                            }
                        }

                        MouseArea {
                            id: contMa
                            anchors.fill: parent
                            enabled: modelData.exists
                            hoverEnabled: true
                            cursorShape: modelData.exists ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onEntered: if (modelData.exists && menuRoot.gameMgr) menuRoot.gameMgr.emitMenuSound("menu_move")
                            onClicked: {
                                menuRoot.gameMgr.emitMenuSound("menu_select")
                                menuRoot.gameMgr.continueSlot(modelData.slot)
                            }
                        }
                    }
                }

                Row {
                    spacing: 14
                    MenuBtn {
                        text: "New Game"
                        onClicked: {
                            menuRoot.gameMgr.emitMenuSound("menu_select")
                            menuRoot.showOverwriteConfirm = false
                            menuRoot.subScreen = "new_slot"
                        }
                    }
                    MenuBtn {
                        text: "Back"
                        soundType: "menu_back"
                        onClicked: menuRoot.subScreen = "main"
                    }
                }
            }

            // New Game: Slot Selection + Overwrite Warning
            Column {
                visible: menuRoot.subScreen === "new_slot"
                width: parent.width
                spacing: 10

                Repeater {
                    model: menuRoot.gameMgr ? menuRoot.gameMgr.saveSlots : []
                    delegate: Rectangle {
                        width: 668
                        height: 76
                        radius: 8
                        color: slotMa.containsMouse ? "#1E2E4A" : "#121C2E"
                        border.color: slotMa.containsMouse ? "#FBBF24" : "#334155"
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.leftMargin: 16
                            spacing: 3
                            Text {
                                text: "Slot " + modelData.slot + (modelData.exists ? (" — " + modelData.act + " (" + modelData.difficultyLabel + ")") : " — Empty Slot")
                                color: "#F8FAFC"
                                font.pixelSize: 14
                                font.bold: true
                                font.family: "Consolas"
                            }
                            Text {
                                text: modelData.exists ? ("Saved: " + modelData.timestamp + " (Click to overwrite)") : "Click to start new campaign in this slot"
                                color: modelData.exists ? "#F59E0B" : "#94A3B8"
                                font.pixelSize: 11
                                font.family: "Consolas"
                            }
                        }
                        MouseArea {
                            id: slotMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onEntered: if (menuRoot.gameMgr) menuRoot.gameMgr.emitMenuSound("menu_move")
                            onClicked: {
                                menuRoot.gameMgr.emitMenuSound("menu_select")
                                menuRoot.pendingSlot = modelData.slot
                                if (modelData.exists) {
                                    menuRoot.showOverwriteConfirm = true
                                } else {
                                    menuRoot.showOverwriteConfirm = false
                                    menuRoot.subScreen = "difficulty"
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    visible: menuRoot.showOverwriteConfirm
                    width: 668
                    height: 54
                    radius: 8
                    color: "#44EF4444"
                    border.color: "#EF4444"
                    Row {
                        anchors.centerIn: parent
                        spacing: 14
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "Overwrite Slot " + menuRoot.pendingSlot + "?"
                            color: "#FECACA"
                            font.bold: true
                            font.family: "Consolas"
                        }
                        MenuBtn {
                            text: "Yes, Overwrite"
                            onClicked: {
                                menuRoot.showOverwriteConfirm = false
                                menuRoot.subScreen = "difficulty"
                            }
                        }
                        MenuBtn {
                            text: "Cancel"
                            soundType: "menu_back"
                            onClicked: menuRoot.showOverwriteConfirm = false
                        }
                    }
                }

                MenuBtn {
                    text: "Back"
                    soundType: "menu_back"
                    onClicked: { menuRoot.showOverwriteConfirm = false; menuRoot.subScreen = "story" }
                }
            }

            // Difficulty Picker
            Column {
                visible: menuRoot.subScreen === "difficulty"
                width: parent.width
                spacing: 12

                Repeater {
                    model: [
                        { id: 0, name: "Easy",   col: "#22C55E", desc: "Damage x0.5, timers x1.5, strike warning 4.5 s, mid-mission checkpoints, slow health regeneration." },
                        { id: 1, name: "Normal", col: "#38BDF8", desc: "Damage x1.0, timers x1.0, warning 3 s, checkpoints at mission start and mid-mission." },
                        { id: 2, name: "Hard",   col: "#EF4444", desc: "Damage x1.5, timers x0.8, warning 2 s, checkpoints at mission start only, no route line on the minimap." }
                    ]
                    delegate: Rectangle {
                        width: 668
                        height: 88
                        radius: 8
                        color: diffMa.containsMouse ? "#1E2E4A" : "#121C2E"
                        border.color: diffMa.containsMouse ? modelData.col : "#334155"
                        border.width: 1.5
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.margins: 16
                            spacing: 4
                            Text {
                                text: modelData.name
                                color: modelData.col
                                font.pixelSize: 17
                                font.bold: true
                                font.family: "Consolas"
                            }
                            Text {
                                width: parent.width
                                wrapMode: Text.WordWrap
                                text: modelData.desc
                                color: "#CBD5E1"
                                font.pixelSize: 12
                                font.family: "Consolas"
                            }
                        }
                        MouseArea {
                            id: diffMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onEntered: if (menuRoot.gameMgr) menuRoot.gameMgr.emitMenuSound("menu_move")
                            onClicked: {
                                menuRoot.gameMgr.emitMenuSound("menu_select")
                                menuRoot.subScreen = "main"
                                menuRoot.gameMgr.startNewGame(menuRoot.pendingSlot, modelData.id)
                            }
                        }
                    }
                }

                MenuBtn {
                    text: "Back"
                    soundType: "menu_back"
                    onClicked: menuRoot.subScreen = "new_slot"
                }
            }
        }
    }

    // =========================================================================
    // 3. EXPLORE MAP PICKER
    // =========================================================================
    Rectangle {
        visible: menuRoot.inMenu && menuRoot.subScreen === "explore"
        enabled: visible
        anchors.centerIn: parent
        width: 520
        height: 430
        radius: 14
        color: "#EC09111E"
        border.color: "#38BDF8"
        border.width: 2

        Column {
            anchors.fill: parent
            anchors.margins: 24
            spacing: 10
            Text {
                text: "EXPLORE MAP — CHOOSE START LOCATION"
                color: "#38BDF8"
                font.pixelSize: 16
                font.bold: true
                font.family: "Consolas"
            }
            Text {
                text: "Free-fly camera with WASD/QE. Press F2 anytime for Sandbox Driving."
                color: "#94A3B8"
                font.pixelSize: 11
                font.family: "Consolas"
            }
            Repeater {
                model: [
                    { id: "ju_gate",          label: "Jadavpur University Gate 3" },
                    { id: "8b_terminal",      label: "Jadavpur 8B Bus Terminal" },
                    { id: "jadavpur_station", label: "Jadavpur Railway Station" },
                    { id: "lake",             label: "Rabindra Sarobar Lake" },
                    { id: "gariahat",         label: "Gariahat Crossing" },
                    { id: "current",          label: "Current Camera View" }
                ]
                delegate: Rectangle {
                    width: 472; height: 42; radius: 6
                    color: expMa.containsMouse ? "#1E3A5F" : "#121C2E"
                    border.color: expMa.containsMouse ? "#38BDF8" : "#334155"
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left; anchors.leftMargin: 14
                        text: modelData.label
                        color: "#F8FAFC"
                        font.pixelSize: 13
                        font.bold: true
                        font.family: "Consolas"
                    }
                    MouseArea {
                        id: expMa; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                        onEntered: if (menuRoot.gameMgr) menuRoot.gameMgr.emitMenuSound("menu_move")
                        onClicked: {
                            menuRoot.gameMgr.emitMenuSound("menu_select")
                            menuRoot.subScreen = "main"
                            menuRoot.gameMgr.startExploreMap(modelData.id)
                        }
                    }
                }
            }
            MenuBtn { text: "Back"; soundType: "menu_back"; onClicked: menuRoot.subScreen = "main" }
        }
    }

    // =========================================================================
    // 4A. STORY SLIDES (Motion Comic — 2.39:1 Letterbox)
    // =========================================================================
    Item {
        id: slidesOverlay
        visible: menuRoot.inSlides
        enabled: visible
        anchors.fill: parent

        readonly property real barHeight: Math.round(parent.height * 0.08) * (menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.letterboxAmount : 1.0)
        readonly property bool reduceFx: menuRoot.gameMgr && menuRoot.gameMgr.reduceMotion

        Rectangle {
            anchors.fill: parent
            color: "#050810"
        }

        // Ken Burns stage with optional micro-shake
        Item {
            id: kbStage
            anchors.fill: parent
            clip: true
            x: menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.shakeX : 0.0
            y: menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.shakeY : 0.0

            Image {
                anchors.fill: parent
                source: menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.prevImageUrl : ""
                visible: source !== "" && (menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.crossfadeAlpha < 0.999 : false)
                fillMode: Image.PreserveAspectCrop
                asynchronous: false
                smooth: true
            }

            Image {
                id: activeSlideImg
                anchors.fill: parent
                source: menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.currentImageUrl : ""
                visible: source !== ""
                opacity: menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.crossfadeAlpha : 1.0
                fillMode: Image.PreserveAspectCrop
                asynchronous: false
                smooth: true
                transform: [
                    Scale {
                        origin.x: activeSlideImg.width * 0.5
                        origin.y: activeSlideImg.height * 0.5
                        xScale: menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.kbScale : 1.0
                        yScale: menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.kbScale : 1.0
                    },
                    Translate {
                        x: (menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.kbOffsetX : 0.0) * activeSlideImg.width
                        y: (menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.kbOffsetY : 0.0) * activeSlideImg.height
                    }
                ]
            }

            // Drifting dust motes
            Item {
                anchors.fill: parent
                visible: Boolean(menuRoot.storySlideCtrl) && menuRoot.storySlideCtrl.fxDust && !slidesOverlay.reduceFx
                Repeater {
                    model: 20
                    delegate: Rectangle {
                        readonly property real baseSpeed: 0.35 + (index % 5) * 0.18
                        readonly property real t: menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.elapsed : 0.0
                        x: ((index * 137 + t * 24.0 * baseSpeed) % (slidesOverlay.width + 40)) - 20
                        y: ((index * 89 + Math.sin(t * 0.9 + index) * 18.0) % (slidesOverlay.height + 20))
                        width: 2 + (index % 3)
                        height: width
                        radius: width * 0.5
                        color: Qt.rgba(1.0, 0.88, 0.65, 0.20 + (index % 4) * 0.08)
                    }
                }
            }

            // Subtle film grain bands / vignette / flicker / flash
            Canvas {
                anchors.fill: parent
                visible: Boolean(menuRoot.storySlideCtrl) && menuRoot.storySlideCtrl.fxVignette
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    var cx = width * 0.5
                    var cy = height * 0.5
                    var rOuter = Math.max(width, height) * 0.72
                    var g = ctx.createRadialGradient(cx, cy, rOuter * 0.42, cx, cy, rOuter)
                    g.addColorStop(0.0, "rgba(0,0,0,0)")
                    g.addColorStop(1.0, "rgba(0,0,0,0.68)")
                    ctx.fillStyle = g
                    ctx.fillRect(0, 0, width, height)
                }
            }

            Rectangle {
                anchors.fill: parent
                visible: Boolean(menuRoot.storySlideCtrl) && menuRoot.storySlideCtrl.fxGrain
                color: Qt.rgba(0.95, 0.90, 0.80, 0.025 + Math.abs(Math.sin((menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.elapsed : 0.0) * 19.0)) * 0.025)
            }

            Rectangle {
                anchors.fill: parent
                color: Qt.rgba(0.03, 0.02, 0.01, menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.flickerAlpha : 0.0)
            }

            Rectangle {
                anchors.fill: parent
                color: Qt.rgba(1.0, 0.96, 0.88, menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.flashAlpha : 0.0)
            }
        }

        // Dip to black
        Rectangle {
            anchors.fill: parent
            color: Qt.rgba(0.0, 0.0, 0.0, menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.dipBlackAlpha : 0.0)
        }

        // 2.39:1 letterbox bars
        Rectangle { anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right; height: slidesOverlay.barHeight; color: "#000000" }
        Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: slidesOverlay.barHeight; color: "#000000" }

        // Subtitle-style typed narration with optional speaker name
        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: slidesOverlay.barHeight + 26
            visible: Boolean(menuRoot.storySlideCtrl) && (menuRoot.storySlideCtrl.typedCaption !== "" || menuRoot.storySlideCtrl.speaker !== "")
            opacity: menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.captionOpacity : 0.0
            spacing: 6

            Rectangle {
                visible: Boolean(menuRoot.storySlideCtrl) && menuRoot.storySlideCtrl.speaker !== ""
                anchors.horizontalCenter: parent.horizontalCenter
                width: speakerRow.implicitWidth + 26
                height: 28
                radius: 6
                color: "#DD92400E"
                border.color: "#FBBF24"
                border.width: 1
                Row {
                    id: speakerRow
                    anchors.centerIn: parent
                    spacing: 8
                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3
                        Repeater {
                            model: 3
                            delegate: Rectangle {
                                width: 3
                                height: 6 + 7 * Math.abs(Math.sin((menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.elapsed : 0.0) * 11.0 + index * 1.4))
                                radius: 1.5
                                anchors.verticalCenter: parent.verticalCenter
                                color: "#FDE68A"
                            }
                        }
                    }
                    Text {
                        id: slideSpeakerTxt
                        anchors.verticalCenter: parent.verticalCenter
                        text: menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.speaker : ""
                        color: "#FEF3C7"
                        font.pixelSize: 14
                        font.bold: true
                        font.family: "Consolas"
                    }
                }
            }

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(slidesOverlay.width - 120, slideCaptionTxt.implicitWidth + 36)
                height: slideCaptionTxt.implicitHeight + 18
                radius: 6
                color: "#B3050912"
                Text {
                    id: slideCaptionTxt
                    anchors.centerIn: parent
                    width: Math.min(slidesOverlay.width - 156, implicitWidth)
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                    text: menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.typedCaption : ""
                    color: "#F8FAFC"
                    font.pixelSize: 21
                    font.bold: true
                    font.family: "Consolas"
                }
            }
        }

        // Skip hint after 2 s + 1 s hold bar
        Column {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 28
            anchors.bottomMargin: slidesOverlay.barHeight + 16
            visible: Boolean(menuRoot.storySlideCtrl) && menuRoot.storySlideCtrl.showSkipHint
            spacing: 4
            Text {
                text: "Skip (Hold Esc or Enter)"
                color: "#CBD5E1"
                font.pixelSize: 12
                font.family: "Consolas"
            }
            Rectangle {
                width: 170; height: 5; radius: 3; color: "#44334155"
                Rectangle {
                    width: parent.width * (menuRoot.storySlideCtrl ? menuRoot.storySlideCtrl.skipHoldProgress : 0.0)
                    height: parent.height; radius: 3; color: "#FBBF24"
                }
            }
        }
    }

    // =========================================================================
    // 4B-1. FULL-SCREEN LOADING SCREEN (Cache Warmup / 600 m Prewarm & Frame Bake)
    // =========================================================================
    Rectangle {
        visible: menuRoot.inBaking
        enabled: visible
        anchors.fill: parent
        color: "#050912"

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#03060D" }
                GradientStop { position: 0.55; color: "#0B1324" }
                GradientStop { position: 1.0; color: "#141016" }
            }
        }

        Column {
            anchors.centerIn: parent
            width: 580
            spacing: 16

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "LAST ROAD OUT"
                color: "#FBBF24"
                font.pixelSize: 38
                font.bold: true
                font.letterSpacing: 5
                font.family: "Consolas"
                style: Text.Outline
                styleColor: "#92400E"
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: menuRoot.incidentCtrl ? menuRoot.incidentCtrl.loadingStatus : "Preparing cinematic cache..."
                color: "#E2E8F0"
                font.pixelSize: 15
                font.family: "Consolas"
            }

            Rectangle {
                width: 580; height: 14; radius: 7; color: "#1E293B"; border.color: "#475569"
                Rectangle {
                    width: Math.max(8, parent.width * (menuRoot.incidentCtrl ? menuRoot.incidentCtrl.bakeProgress : 0.0))
                    height: parent.height; radius: 7; color: "#FBBF24"
                }
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 16
                Text {
                    text: Math.round((menuRoot.incidentCtrl ? menuRoot.incidentCtrl.bakeProgress : 0.0) * 100) + "%"
                    color: "#FBBF24"
                    font.pixelSize: 14
                    font.bold: true
                    font.family: "Consolas"
                }
                Text {
                    text: (menuRoot.incidentCtrl && menuRoot.incidentCtrl.cacheValid)
                          ? "Cache verified • Streaming from disk ring buffer"
                          : "Building local cache (saves automatically for instant future replay)"
                    color: "#94A3B8"
                    font.pixelSize: 12
                    font.family: "Consolas"
                }
            }
        }
    }

    // =========================================================================
    // 4B-2. THE INCIDENT (Baked Ring-Buffer Playback / Live Adaptive Fallback)
    // =========================================================================
    Item {
        id: incidentOverlay
        anchors.fill: parent
        visible: menuRoot.inIncident
        enabled: visible

        readonly property real barHeight: Math.round(parent.height * 0.115)

        // Baked stream image (solid backdrop; hidden when mode === 4 live 3D fallback)
        Rectangle {
            anchors.fill: parent
            color: "#000000"
            visible: Boolean(menuRoot.incidentCtrl) && menuRoot.incidentCtrl.mode === 3
        }
        Image {
            anchors.fill: parent
            visible: Boolean(menuRoot.incidentCtrl) && menuRoot.incidentCtrl.mode === 3
            source: (visible && menuRoot.incidentCtrl) ? menuRoot.incidentCtrl.currentFrameUrl : ""
            cache: false
            asynchronous: false
            smooth: true
            fillMode: Image.PreserveAspectCrop
        }

        // Horizon white flash + fade to black
        Rectangle {
            anchors.fill: parent
            color: Qt.rgba(1.0, 0.94, 0.85, menuRoot.incidentCtrl ? menuRoot.incidentCtrl.horizonFlash : 0.0)
        }
        Rectangle {
            anchors.fill: parent
            color: Qt.rgba(0.0, 0.0, 0.0, menuRoot.incidentCtrl ? menuRoot.incidentCtrl.fadeBlackAlpha : 0.0)
        }

        // Top & Bottom 2.39:1 letterbox bars
        Rectangle { anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right; height: incidentOverlay.barHeight; color: "#000000" }
        Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: incidentOverlay.barHeight; color: "#000000" }

        // Title Slam (20.0 - 23.0 s)
        Column {
            anchors.centerIn: parent
            visible: Boolean(menuRoot.incidentCtrl) && menuRoot.incidentCtrl.titleVisible
            scale: menuRoot.incidentCtrl ? menuRoot.incidentCtrl.titleScale : 1.0
            spacing: 10
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "LAST ROAD OUT"
                color: "#FFFFFF"
                font.pixelSize: 64
                font.bold: true
                font.letterSpacing: 6
                font.family: "Consolas"
                style: Text.Outline
                styleColor: Qt.rgba(1.0, 0.48, 0.12, menuRoot.incidentCtrl ? menuRoot.incidentCtrl.titleGlow : 0.7)
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Escape the city."
                color: "#FBBF24"
                font.pixelSize: 22
                font.italic: true
                font.family: "Consolas"
            }
        }

        // Hold Esc / Enter to skip hint (after 2 s)
        Column {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 28
            anchors.bottomMargin: incidentOverlay.barHeight + 16
            visible: Boolean(menuRoot.incidentCtrl) && menuRoot.incidentCtrl.showSkipHint
            spacing: 4
            Text {
                text: "Skip (Hold Esc or Enter)"
                color: "#CBD5E1"
                font.pixelSize: 12
                font.family: "Consolas"
            }
            Rectangle {
                width: 170; height: 5; radius: 3; color: "#44334155"
                Rectangle {
                    width: parent.width * (menuRoot.incidentCtrl ? menuRoot.incidentCtrl.skipHoldProgress : 0.0)
                    height: parent.height; radius: 3; color: "#FBBF24"
                }
            }
        }
    }

    // =========================================================================
    // 4C. BRIEFING SCREEN (Key Art + Ken Burns + Typed Text + Begin/Skip)
    // =========================================================================
    Rectangle {
        visible: menuRoot.inBriefing
        enabled: visible
        anchors.fill: parent
        color: "#060A14"

        // Key Art image with slow Ken Burns pan & zoom
        Item {
            anchors.fill: parent
            clip: true
            Image {
                anchors.fill: parent
                source: (menuRoot.storySlideCtrl && menuRoot.storySlideCtrl.briefingFallbackImageUrl !== "")
                        ? menuRoot.storySlideCtrl.briefingFallbackImageUrl
                        : ((menuRoot.gameMgr && menuRoot.gameMgr.briefingArtUrls.length > 0)
                           ? menuRoot.gameMgr.briefingArtUrls[menuRoot.briefingArtIdx % menuRoot.gameMgr.briefingArtUrls.length]
                           : "")
                fillMode: Image.PreserveAspectCrop
                visible: source !== ""

                SequentialAnimation on scale {
                    loops: Animation.Infinite
                    running: menuRoot.inBriefing
                    NumberAnimation { from: 1.0; to: 1.09; duration: 9000; easing.type: Easing.InOutSine }
                    NumberAnimation { from: 1.09; to: 1.0; duration: 9000; easing.type: Easing.InOutSine }
                }
            }
        }

        // Gradient readability scrim
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#55050912" }
                GradientStop { position: 0.55; color: "#AA050912" }
                GradientStop { position: 1.0; color: "#EE050912" }
            }
        }

        Column {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 56
            spacing: 18

            Text {
                text: "PROLOGUE BRIEFING"
                color: "#FBBF24"
                font.pixelSize: 15
                font.bold: true
                font.letterSpacing: 2
                font.family: "Consolas"
            }

            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: menuRoot.briefingFullText.slice(0, menuRoot.briefingChars)
                color: "#F8FAFC"
                font.pixelSize: 20
                lineHeight: 1.35
                font.family: "Consolas"
            }

            Row {
                spacing: 14
                MenuBtn {
                    text: "Begin"
                    onClicked: {
                        menuRoot.gameMgr.emitMenuSound("menu_select")
                        menuRoot.briefingFadingOut = true
                    }
                }
                MenuBtn {
                    text: "Skip"
                    onClicked: {
                        menuRoot.gameMgr.emitMenuSound("menu_select")
                        menuRoot.briefingFadingOut = false
                        menuRoot.gameMgr.finishBriefingAndStartPrologue()
                    }
                }
            }
        }

        Rectangle {
            anchors.fill: parent
            color: "#000000"
            opacity: menuRoot.briefingFadingOut ? 1.0 : 0.0
            visible: opacity > 0.001
            Behavior on opacity {
                NumberAnimation { duration: 450; easing.type: Easing.InOutQuad }
            }
            onOpacityChanged: {
                if (menuRoot.briefingFadingOut && opacity >= 0.99 && menuRoot.inBriefing) {
                    menuRoot.briefingFadingOut = false
                    menuRoot.gameMgr.finishBriefingAndStartPrologue()
                }
            }
        }
    }

    // =========================================================================
    // 5. PAUSE MENU
    // =========================================================================
    Rectangle {
        visible: menuRoot.inPaused && menuRoot.subScreen !== "settings" && menuRoot.subScreen !== "controls"
        enabled: visible
        anchors.fill: parent
        color: "#AA040812"

        Rectangle {
            anchors.centerIn: parent
            width: 420
            height: 360
            radius: 14
            color: "#EE09111E"
            border.color: "#38BDF8"
            border.width: 2

            Column {
                anchors.centerIn: parent
                width: 340
                spacing: 10

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "PAUSED"
                    color: "#F8FAFC"
                    font.pixelSize: 24
                    font.bold: true
                    font.letterSpacing: 3
                    font.family: "Consolas"
                }

                MenuBtn { width: 340; text: "Resume"; soundType: "game_resume"; onClicked: menuRoot.gameMgr.resumeGame() }
                MenuBtn { width: 340; text: "Restart from Checkpoint"; soundType: "game_resume"; onClicked: menuRoot.gameMgr.restartFromCheckpoint() }
                MenuBtn {
                    width: 340
                    text: "Save"
                    soundType: "purchase_success"
                    enabled: menuRoot.gameMgr && menuRoot.gameMgr.storyActive
                    onClicked: menuRoot.gameMgr.saveCurrentSlot()
                }
                MenuBtn { width: 340; text: "Settings"; onClicked: menuRoot.openSettings(true) }
                MenuBtn {
                    width: 340
                    text: "Back to Main Menu"
                    soundType: "menu_back"
                    onClicked: menuRoot.showExitConfirm = true
                }

                Row {
                    visible: menuRoot.showExitConfirm
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 10
                    Text { anchors.verticalCenter: parent.verticalCenter; text: "Exit to menu?"; color: "#FCA5A5"; font.family: "Consolas" }
                    MenuBtn { text: "Yes"; soundType: "menu_back"; onClicked: { menuRoot.showExitConfirm = false; menuRoot.gameMgr.returnToMainMenu() } }
                    MenuBtn { text: "No"; soundType: "menu_back"; onClicked: menuRoot.showExitConfirm = false }
                }
            }
        }
    }

    // =========================================================================
    // 5B. GAME OVER SCREEN (0 HP or Timer Expired)
    // =========================================================================
    Rectangle {
        visible: menuRoot.inGameOver
        enabled: visible
        anchors.fill: parent
        color: "#CC090406"

        Rectangle {
            anchors.centerIn: parent
            width: 440
            height: 280
            radius: 14
            color: "#EE14090D"
            border.color: "#EF4444"
            border.width: 2

            Column {
                anchors.centerIn: parent
                width: 360
                spacing: 12

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "GAME OVER"
                    color: "#F87171"
                    font.pixelSize: 30
                    font.bold: true
                    font.letterSpacing: 4
                    font.family: "Consolas"
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: menuRoot.gameMgr ? menuRoot.gameMgr.gameOverReason : "Vehicle Destroyed"
                    color: "#E2E8F0"
                    font.pixelSize: 13
                    font.family: "Consolas"
                }

                Item { width: 1; height: 6 }

                MenuBtn {
                    width: 360
                    text: "Retry from checkpoint"
                    soundType: "game_resume"
                    onClicked: {
                        menuRoot.gameMgr.restartFromCheckpoint()
                    }
                }
                MenuBtn {
                    width: 360
                    text: "Main menu"
                    soundType: "menu_back"
                    onClicked: {
                        menuRoot.gameMgr.returnToMainMenu()
                    }
                }
            }
        }
    }

    // =========================================================================
    // 6. SETTINGS OVERLAY (Accessible from Main Menu & Pause Menu)
    // =========================================================================
    Rectangle {
        visible: (menuRoot.inMenu || menuRoot.inPaused) && (menuRoot.subScreen === "settings" || menuRoot.subScreen === "controls")
        enabled: visible
        anchors.centerIn: parent
        width: 640
        height: 520
        radius: 14
        color: "#F209111E"
        border.color: "#38BDF8"
        border.width: 2

        Column {
            visible: menuRoot.subScreen === "settings"
            anchors.fill: parent
            anchors.margins: 24
            spacing: 12

            Text {
                text: "SETTINGS"
                color: "#38BDF8"
                font.pixelSize: 20
                font.bold: true
                font.family: "Consolas"
            }

            // Graphics Preset
            Row {
                spacing: 12
                Text { width: 170; anchors.verticalCenter: parent.verticalCenter; text: "Graphics Preset:"; color: "#F8FAFC"; font.family: "Consolas" }
                Repeater {
                    model: ["Low", "Medium", "High"]
                    delegate: MenuBtn {
                        text: modelData + (menuRoot.gameMgr && menuRoot.gameMgr.graphicsPreset === index ? " *" : "")
                        onClicked: menuRoot.gameMgr.graphicsPreset = index
                    }
                }
            }

            // FOV Slider
            Row {
                spacing: 12
                Text {
                    width: 170; anchors.verticalCenter: parent.verticalCenter
                    text: "FOV: " + Math.round(menuRoot.gameMgr ? menuRoot.gameMgr.fovSetting : 68) + "°"
                    color: "#F8FAFC"; font.family: "Consolas"
                }
                MenuSlider {
                    width: 300; from: 55; to: 95; stepSize: 1
                    value: menuRoot.gameMgr ? menuRoot.gameMgr.fovSetting : 68
                    onMoved: menuRoot.gameMgr.fovSetting = value
                }
            }

            // Volume Sliders (Stubs)
            Row {
                spacing: 12
                Text { width: 170; anchors.verticalCenter: parent.verticalCenter; text: "Master Vol: " + (menuRoot.gameMgr ? menuRoot.gameMgr.masterVolume : 85) + "%"; color: "#CBD5E1"; font.family: "Consolas" }
                MenuSlider { width: 300; from: 0; to: 100; stepSize: 5; value: menuRoot.gameMgr ? menuRoot.gameMgr.masterVolume : 85; onMoved: menuRoot.gameMgr.masterVolume = value }
            }
            Row {
                spacing: 12
                Text { width: 170; anchors.verticalCenter: parent.verticalCenter; text: "Music Vol: " + (menuRoot.gameMgr ? menuRoot.gameMgr.musicVolume : 75) + "%"; color: "#CBD5E1"; font.family: "Consolas" }
                MenuSlider { width: 300; from: 0; to: 100; stepSize: 5; value: menuRoot.gameMgr ? menuRoot.gameMgr.musicVolume : 75; onMoved: menuRoot.gameMgr.musicVolume = value }
            }
            Row {
                spacing: 12
                Text { width: 170; anchors.verticalCenter: parent.verticalCenter; text: "SFX Vol: " + (menuRoot.gameMgr ? menuRoot.gameMgr.sfxVolume : 85) + "%"; color: "#CBD5E1"; font.family: "Consolas" }
                MenuSlider { width: 300; from: 0; to: 100; stepSize: 5; value: menuRoot.gameMgr ? menuRoot.gameMgr.sfxVolume : 85; onMoved: menuRoot.gameMgr.sfxVolume = value }
            }

            // Accessibility toggle
            MenuCheckBox {
                text: "Reduce flashing and camera shake"
                checked: menuRoot.gameMgr ? menuRoot.gameMgr.reduceMotion : false
                onToggled: menuRoot.gameMgr.reduceMotion = checked
            }

            // Locked difficulty badge during story
            Text {
                visible: menuRoot.gameMgr && menuRoot.gameMgr.difficultyLocked
                text: "Story Difficulty: " + (menuRoot.gameMgr ? menuRoot.gameMgr.difficultyLabel : "Normal") + " (Locked for active save)"
                color: "#FBBF24"
                font.pixelSize: 12
                font.family: "Consolas"
            }

            Row {
                spacing: 12
                MenuBtn { text: "Controls Help"; onClicked: menuRoot.subScreen = "controls" }
                MenuBtn {
                    text: "Replay Intro"
                    onClicked: {
                        menuRoot.subScreen = "main"
                        menuRoot.gameMgr.replayIntroCinematic()
                    }
                }
                MenuBtn { text: "Back"; soundType: "menu_back"; onClicked: menuRoot.subScreen = "main" }
            }
        }

        Column {
            visible: menuRoot.subScreen === "controls"
            anchors.fill: parent
            anchors.margins: 24
            spacing: 8
            Text { text: "CONTROLS"; color: "#38BDF8"; font.pixelSize: 20; font.bold: true; font.family: "Consolas" }
            Text {
                text: "WASD / Arrows : Drive (Car) or Move (Free-Fly)\n" +
                      "Space         : Handbrake Drift\n" +
                      "C             : Cycle Camera (Chase / Cockpit / Hood)\n" +
                      "V             : Cycle Drive Mode (CITY / SPORT / TURBO)\n" +
                      "M / [ ] / Tab : Minimap Mode / Zoom / Full 5km Map\n" +
                      "R             : Repair & Reset (Repair in Sandbox only)\n" +
                      "F2            : Toggle Free-Fly / Sandbox Driving\n" +
                      "F1..F12 / F17 : Debug Tools & Replay Intro\n" +
                      "Esc           : Pause Menu / Back"
                color: "#E2E8F0"
                font.pixelSize: 13
                lineHeight: 1.45
                font.family: "Consolas"
            }
            MenuBtn { text: "Back"; soundType: "menu_back"; onClicked: menuRoot.subScreen = "settings" }
        }
    }
}
