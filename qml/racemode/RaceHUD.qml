import QtQuick

Item {
    id: hudRoot
    anchors.fill: parent

    required property var vehicle
    required property var opponent
    required property var routeMgr
    required property var raceMgr
    property color playerColor: vehicle ? vehicle.paintColor : "#EF4444"

    // Dynamic Nitro speed-lines vignette & edge streaks
    Item {
        anchors.fill: parent
        visible: vehicle && vehicle.nitroActive
        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.color: "#7738BDF8"
            border.width: 7
        }
        Rectangle {
            anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
            width: 24
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "#4438BDF8" }
                GradientStop { position: 1.0; color: "transparent" }
            }
        }
        Rectangle {
            anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom
            width: 24
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "transparent" }
                GradientStop { position: 1.0; color: "#4438BDF8" }
            }
        }
    }

    // Slipstream / Drafting indicator badge
    Rectangle {
        visible: vehicle && vehicle.isDrafting && !vehicle.nitroActive
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 96
        width: 176; height: 26; radius: 6
        color: "#CC0369A1"
        border.color: "#38BDF8"; border.width: 1
        Text {
            anchors.centerIn: parent
            text: "SLIPSTREAM +NITRO"
            color: "#E0F2FE"; font.pixelSize: 11; font.bold: true; font.family: "Consolas"
        }
    }

    // Impact red flash + EMP purple electric vignette & counter prompt
    Rectangle {
        anchors.fill: parent
        visible: vehicle && vehicle.impactFlash > 0.02
        color: Qt.rgba(0.95, 0.12, 0.12, vehicle ? Math.min(0.28, vehicle.impactFlash * 0.35) : 0.0)
    }
    Rectangle {
        anchors.fill: parent
        visible: vehicle && vehicle.empActive
        color: Qt.rgba(0.62, 0.14, 0.92, vehicle ? (0.12 + vehicle.empPulseFlash * 0.22) : 0.0)
        border.color: "#D8B4FE"
        border.width: 6
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 128
            width: 248; height: 30; radius: 6
            color: "#DD4C1D95"
            border.color: "#E9D5FF"; border.width: 1
            Text {
                anchors.centerIn: parent
                text: vehicle ? ("EMP HIT! " + vehicle.empRemainingSec.toFixed(1) + "s  [" + (vehicle.playerIndex === 0 ? "G" : "NUM1") + "] COUNTER (15c)") : ""
                color: "#FAF5FF"; font.pixelSize: 10; font.bold: true; font.family: "Consolas"
            }
        }
    }

    // Top-Left: Player Badge + Position (1st / 2nd)
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: 48
        anchors.leftMargin: 12
        width: 152
        height: 44
        radius: 8
        color: "#CC09111E"
        border.color: hudRoot.playerColor
        border.width: 2

        Row {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 10

            Rectangle {
                width: 42; height: 28; radius: 5
                color: (vehicle && vehicle.racePosition === 1) ? "#F59E0B" : "#334155"
                Text {
                    anchors.centerIn: parent
                    text: (vehicle && vehicle.racePosition === 1) ? "1ST" : "2ND"
                    color: (vehicle && vehicle.racePosition === 1) ? "#0F172A" : "#F8FAFC"
                    font.pixelSize: 14
                    font.bold: true
                    font.family: "Consolas"
                }
            }

            Column {
                anchors.verticalCenter: parent.verticalCenter
                Text {
                    text: vehicle ? vehicle.playerName : "PLAYER"
                    color: hudRoot.playerColor
                    font.pixelSize: 12
                    font.bold: true
                    font.family: "Consolas"
                }
                Text {
                    text: vehicle ? (vehicle.distRemainingM >= 1000
                                     ? (vehicle.distRemainingM / 1000.0).toFixed(2) + " km left"
                                     : Math.round(vehicle.distRemainingM) + " m left") : ""
                    color: "#E2E8F0"
                    font.pixelSize: 10
                    font.family: "Consolas"
                }
            }
        }
    }

    // Top-Center: Intelligent Turn Guidance + Stage Distance + BRAKE FOR TURN
    Column {
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: 48
        spacing: 5

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.max(190, Math.min(hudRoot.width - 332, 260))
            height: 54
            radius: 8
            color: (vehicle && vehicle.brakeWarningActive) ? "#D97C2D12" : "#CC09111E"
            border.color: (vehicle && vehicle.brakeWarningActive) ? "#F97316" : "#38BDF8"
            border.width: (vehicle && vehicle.brakeWarningActive) ? 2 : 1

            Row {
                anchors.fill: parent
                anchors.margins: 7
                spacing: 8
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: vehicle ? vehicle.turnArrow : "↑"
                    color: (vehicle && vehicle.brakeWarningActive) ? "#FACC15" : "#00F0D4"
                    font.pixelSize: 22
                    font.bold: true
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 36
                    spacing: 1
                    Row {
                        spacing: 6
                        Text {
                            text: vehicle ? vehicle.turnInstruction : ""
                            color: "#F8FAFC"
                            font.pixelSize: 11
                            font.bold: true
                            font.family: "Consolas"
                        }
                        Text {
                            text: vehicle ? vehicle.turnStageText : ""
                            color: "#38BDF8"
                            font.pixelSize: 10
                            font.bold: true
                            font.family: "Consolas"
                        }
                    }
                    Text {
                        text: vehicle ? (vehicle.nextStreetName + "  •  " + vehicle.surfaceType) : ""
                        color: "#94A3B8"
                        font.pixelSize: 9
                        font.family: "Consolas"
                        elide: Text.ElideRight
                        width: parent.width
                    }
                }
            }
        }

        // BRAKE FOR TURN warning pill
        Rectangle {
            visible: vehicle && vehicle.brakeWarningActive
            anchors.horizontalCenter: parent.horizontalCenter
            width: brkTxt.implicitWidth + 24
            height: 24
            radius: 5
            color: "#E6DC2626"
            border.color: "#FDE047"
            border.width: 1.5
            Text {
                id: brkTxt
                anchors.centerIn: parent
                text: vehicle ? ("BRAKE FOR TURN! (<= " + vehicle.suggestedCornerSpeedKmh + " km/h)") : "BRAKE!"
                color: "#FFFFFF"
                font.pixelSize: 11
                font.bold: true
                font.family: "Consolas"
            }
        }
    }

    // Top-Right: Minimap
    RaceMinimap {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 48
        anchors.rightMargin: 12
        width: 136
        height: 136
        radius: 68
        routeMgr: hudRoot.routeMgr
        focusVehicle: hudRoot.vehicle
        otherVehicle: hudRoot.opponent
        accentColor: hudRoot.playerColor
    }

    // Wrong Way Alert
    Rectangle {
        visible: vehicle && vehicle.wrongWay
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -70
        width: 170; height: 34; radius: 6
        color: "#E6991B1B"
        border.color: "#FCA5A5"
        border.width: 2
        Text {
            anchors.centerIn: parent
            text: "WRONG WAY!"
            color: "#FFFFFF"
            font.pixelSize: 15
            font.bold: true
            font.family: "Consolas"
        }
    }

    // Takedown / Status / EMP Active Banners
    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -118
        spacing: 6

        Rectangle {
            visible: vehicle && vehicle.empActive
            anchors.horizontalCenter: parent.horizontalCenter
            width: empHitTxt.implicitWidth + 24
            height: 30
            radius: 7
            color: "#E64C1D95"
            border.color: "#E879F9"
            border.width: 2
            Text {
                id: empHitTxt
                anchors.centerIn: parent
                text: vehicle ? ("EMP SLOWDOWN " + vehicle.empRemainingSec.toFixed(1) + "s  •  COUNTER [" +
                                 (vehicle.playerIndex === 0 ? "G" : "NUM1/RALT") + "] (15c)") : ""
                color: "#F5D0FE"
                font.pixelSize: 12
                font.bold: true
                font.family: "Consolas"
            }
        }

        Rectangle {
            visible: vehicle && vehicle.statusBannerVisible
            anchors.horizontalCenter: parent.horizontalCenter
            width: stTxt.implicitWidth + 24
            height: 30
            radius: 7
            color: "#E60F172A"
            border.color: vehicle ? vehicle.statusBannerColor : "#38BDF8"
            border.width: 2
            Text {
                id: stTxt
                anchors.centerIn: parent
                text: vehicle ? vehicle.statusBannerText : ""
                color: vehicle ? vehicle.statusBannerColor : "#38BDF8"
                font.pixelSize: 12
                font.bold: true
                font.family: "Consolas"
            }
        }

        Rectangle {
            visible: vehicle && vehicle.takedownBannerVisible
            anchors.horizontalCenter: parent.horizontalCenter
            width: tdTxt.implicitWidth + 28
            height: 34
            radius: 8
            color: "#E60F172A"
            border.color: "#FACC15"
            border.width: 2
            Text {
                id: tdTxt
                anchors.centerIn: parent
                text: vehicle ? vehicle.takedownBannerText : ""
                color: "#FACC15"
                font.pixelSize: 14
                font.bold: true
                font.family: "Consolas"
            }
        }
    }

    // Bottom-Left: Coins + Tactical Abilities (Buy Nitro / EMP / Counter) + Drift + Key Hints
    Column {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.margins: 12
        spacing: 5

        Rectangle {
            visible: vehicle && (vehicle.activeDriftCombo > 5 || vehicle.isDrafting)
            width: 160; height: 24; radius: 6
            color: "#CC09111E"
            border.color: (vehicle && vehicle.isDrafting) ? "#38BDF8" : "#F59E0B"
            Text {
                anchors.centerIn: parent
                text: (vehicle && vehicle.activeDriftCombo > 5)
                      ? ("DRIFT +" + vehicle.activeDriftCombo)
                      : "SLIPSTREAM +NITRO"
                color: (vehicle && vehicle.isDrafting) ? "#38BDF8" : "#FBBF24"
                font.pixelSize: 11
                font.bold: true
                font.family: "Consolas"
            }
        }

        // Coin Wallet + Ability Readiness Bar
        Row {
            spacing: 6
            Rectangle {
                width: 74; height: 28; radius: 7
                color: "#D909111E"
                border.color: "#FACC15"
                border.width: 1.5
                Text {
                    anchors.centerIn: parent
                    text: "COINS " + (vehicle ? vehicle.coins : 0)
                    color: "#FDE047"
                    font.pixelSize: 11
                    font.bold: true
                    font.family: "Consolas"
                }
            }

            Rectangle {
                width: 78; height: 28; radius: 7
                color: (vehicle && vehicle.coins >= 30 && vehicle.nitro < 99) ? "#CC083344" : "#CC09111E"
                border.color: (vehicle && vehicle.coins >= 30 && vehicle.nitro < 99) ? "#22D3EE" : "#334155"
                Text {
                    anchors.centerIn: parent
                    text: (vehicle && vehicle.playerIndex === 0 ? "[Q] " : "[RSH] ") + "30c N+"
                    color: (vehicle && vehicle.coins >= 30 && vehicle.nitro < 99) ? "#67E8F9" : "#64748B"
                    font.pixelSize: 10
                    font.bold: true
                    font.family: "Consolas"
                }
            }

            Rectangle {
                property bool ready: vehicle && vehicle.coins >= 50 && vehicle.empAttackCooldownSec <= 0.05
                width: 82; height: 28; radius: 7
                color: ready ? "#CC3B0764" : "#CC09111E"
                border.color: ready ? "#C084FC" : "#334155"
                Text {
                    anchors.centerIn: parent
                    text: (vehicle && vehicle.empAttackCooldownSec > 0.1)
                          ? ("EMP " + Math.ceil(vehicle.empAttackCooldownSec) + "s")
                          : ((vehicle && vehicle.playerIndex === 0 ? "[F] " : "[RCT] ") + "50c EMP")
                    color: parent.ready ? "#E9D5FF" : "#64748B"
                    font.pixelSize: 10
                    font.bold: true
                    font.family: "Consolas"
                }
            }

            Rectangle {
                property bool canCounter: vehicle && vehicle.empActive && vehicle.coins >= 15
                width: 82; height: 28; radius: 7
                color: canCounter ? "#CC052E16" : "#CC09111E"
                border.color: canCounter ? "#4ADE80" : "#334155"
                Text {
                    anchors.centerIn: parent
                    text: (vehicle && vehicle.playerIndex === 0 ? "[G] " : "[N1] ") + "15c DEF"
                    color: parent.canCounter ? "#86EFAC" : "#64748B"
                    font.pixelSize: 10
                    font.bold: true
                    font.family: "Consolas"
                }
            }
        }

        Rectangle {
            width: 348; height: 34; radius: 8
            color: "#CC09111E"
            border.color: "#334155"
            Column {
                anchors.centerIn: parent
                spacing: 1
                Text {
                    text: vehicle ? ("DRIFT: " + vehicle.driftScore + "  |  TD: " + vehicle.takedowns + "  |  CAM [" + (vehicle.playerIndex === 0 ? "C" : "V/N2") + "]") : ""
                    color: "#CBD5E1"
                    font.pixelSize: 10
                    font.bold: true
                    font.family: "Consolas"
                }
                Text {
                    text: (vehicle && vehicle.playerIndex === 0)
                          ? "WASD • SPACE Drift • E Nitro • Q Buy • F EMP • G Def • R Reset"
                          : "ARROWS • ENT Drift • NUM0 Nit • RSH Buy • RCT EMP • N1 Def • BKSP"
                    color: "#64748B"
                    font.pixelSize: 8
                    font.family: "Consolas"
                }
            }
        }
    }

    // Bottom-Right: Speedometer + Gear + Nitro Bar
    Rectangle {
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        anchors.margins: 14
        width: 176
        height: 68
        radius: 10
        color: "#D909111E"
        border.color: (vehicle && vehicle.nitroActive) ? "#38BDF8" : hudRoot.playerColor
        border.width: 2

        Column {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 5

            Row {
                width: parent.width
                spacing: 6
                Text {
                    text: vehicle ? Math.round(vehicle.speedKmh).toString() : "0"
                    color: "#F8FAFC"
                    font.pixelSize: 26
                    font.bold: true
                    font.family: "Consolas"
                }
                Text {
                    anchors.baseline: parent.children[0].baseline
                    text: "KM/H"
                    color: "#94A3B8"
                    font.pixelSize: 10
                    font.family: "Consolas"
                }
                Item { width: 8; height: 1 }
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 26; height: 24; radius: 4
                    color: "#1E293B"
                    border.color: "#475569"
                    Text {
                        anchors.centerIn: parent
                        text: vehicle ? vehicle.gearString : "1"
                        color: "#FBBF24"
                        font.pixelSize: 13
                        font.bold: true
                        font.family: "Consolas"
                    }
                }
            }

            // Nitro Bar
            Rectangle {
                width: parent.width
                height: 10
                radius: 5
                color: "#1E293B"
                border.color: "#334155"
                Rectangle {
                    height: parent.height - 2
                    y: 1; x: 1
                    width: Math.max(0, (parent.width - 2) * ((vehicle ? vehicle.nitro : 0.0) / 100.0))
                    radius: 4
                    color: (vehicle && vehicle.nitroActive) ? "#38BDF8" : ((vehicle && vehicle.nitro >= 8.0) ? "#06B6D4" : "#475569")
                }
                Text {
                    anchors.centerIn: parent
                    text: (vehicle && vehicle.nitroActive) ? "NITRO!" : "NITRO"
                    color: "#F8FAFC"
                    font.pixelSize: 7
                    font.bold: true
                    font.family: "Consolas"
                }
            }
        }
    }
}
