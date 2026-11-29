import QtQuick
import QtQuick3D

Node {
    id: carRoot

    property color paintColor: "#EF4444"
    property real wheelRollDeg: 0.0
    property real steerAngleDeg: 0.0
    property real pitchDeg: 0.0
    property real rollDeg: 0.0
    property bool isBraking: false
    property bool nitroActive: false
    property bool castsShadows: true
    property bool hideBodyForHoodCam: false

    readonly property PrincipledMaterial bodyPaintMat: PrincipledMaterial {
        baseColor: carRoot.paintColor
        roughness: 0.25
        metalness: 0.18
        clearcoatAmount: 0.60
        clearcoatRoughnessAmount: 0.10
        alphaMode: PrincipledMaterial.Opaque
        cullMode: Material.BackFaceCulling
    }

    readonly property PrincipledMaterial stripeMat: PrincipledMaterial {
        baseColor: "#F8FAFC"
        roughness: 0.28
        metalness: 0.10
        alphaMode: PrincipledMaterial.Opaque
        cullMode: Material.BackFaceCulling
    }

    readonly property PrincipledMaterial glassMat: PrincipledMaterial {
        baseColor: "#131D28"
        roughness: 0.08
        metalness: 0.20
        opacity: 0.48
        alphaMode: PrincipledMaterial.Blend
        cullMode: Material.BackFaceCulling
    }

    readonly property PrincipledMaterial trimMat: PrincipledMaterial {
        baseColor: "#141619"
        roughness: 0.72
        metalness: 0.05
        alphaMode: PrincipledMaterial.Opaque
        cullMode: Material.BackFaceCulling
    }

    readonly property PrincipledMaterial tyreMat: PrincipledMaterial {
        baseColor: "#161719"
        roughness: 0.88
        metalness: 0.02
        alphaMode: PrincipledMaterial.Opaque
        cullMode: Material.BackFaceCulling
    }

    readonly property PrincipledMaterial rimMat: PrincipledMaterial {
        baseColor: "#E2E8F0"
        roughness: 0.22
        metalness: 0.82
        alphaMode: PrincipledMaterial.Opaque
        cullMode: Material.BackFaceCulling
    }

    readonly property PrincipledMaterial headlightMat: PrincipledMaterial {
        baseColor: "#FFFFFF"
        emissiveFactor: Qt.vector3d(2.2, 2.2, 2.1)
        lighting: PrincipledMaterial.NoLighting
    }

    readonly property PrincipledMaterial taillightMat: PrincipledMaterial {
        baseColor: carRoot.isBraking ? "#FF1E1E" : "#B91C1C"
        emissiveFactor: carRoot.isBraking ? Qt.vector3d(3.2, 0.15, 0.15) : Qt.vector3d(0.9, 0.06, 0.06)
        lighting: PrincipledMaterial.NoLighting
    }

    readonly property PrincipledMaterial nitroGlowMat: PrincipledMaterial {
        baseColor: "#38BDF8"
        emissiveFactor: Qt.vector3d(0.4, 2.8, 4.2)
        lighting: PrincipledMaterial.NoLighting
        opacity: 0.88
        alphaMode: PrincipledMaterial.Blend
    }

    readonly property PrincipledMaterial shadowDiscMat: PrincipledMaterial {
        baseColor: "#000000"
        opacity: 0.45
        lighting: PrincipledMaterial.NoLighting
        alphaMode: PrincipledMaterial.Blend
        depthDrawMode: Material.NeverDepthDraw
    }

    // Grounded contact shadow quad directly under wheels (eliminates floating perception)
    Model {
        position: Qt.vector3d(0, 0.02, 0)
        scale: Qt.vector3d(0.020, 0.0002, 0.042)
        source: "#Cube"
        materials: [shadowDiscMat]
        castsShadows: false
        receivesShadows: false
    }

    Node {
        id: sprungBody
        visible: !carRoot.hideBodyForHoodCam
        eulerRotation.x: carRoot.pitchDeg
        eulerRotation.z: carRoot.rollDeg

        // Lower body chassis (4.0m x 1.8m)
        Model {
            position: Qt.vector3d(0, 0.42, 0)
            scale: Qt.vector3d(0.0180, 0.0052, 0.0400)
            source: "#Cube"
            materials: [bodyPaintMat]
            castsShadows: carRoot.castsShadows
            receivesShadows: true
        }

        // Twin racing stripes along bonnet & roof
        Model {
            position: Qt.vector3d(-0.20, 0.685, -1.25)
            scale: Qt.vector3d(0.0014, 0.0002, 0.0145)
            source: "#Cube"
            materials: [stripeMat]
        }
        Model {
            position: Qt.vector3d(0.20, 0.685, -1.25)
            scale: Qt.vector3d(0.0014, 0.0002, 0.0145)
            source: "#Cube"
            materials: [stripeMat]
        }

        // Cabin greenhouse
        Model {
            position: Qt.vector3d(0, 0.92, 0.22)
            scale: Qt.vector3d(0.0148, 0.0046, 0.0195)
            source: "#Cube"
            materials: [bodyPaintMat]
            castsShadows: carRoot.castsShadows
            receivesShadows: true
        }
        // Front windscreen
        Model {
            position: Qt.vector3d(0, 0.90, -0.78)
            eulerRotation.x: -36
            scale: Qt.vector3d(0.0142, 0.0004, 0.0085)
            source: "#Cube"
            materials: [glassMat]
        }
        // Cockpit Dashboard (Authentic Kolkata RHD Layout)
        Model {
            position: Qt.vector3d(0, 0.78, -0.66)
            scale: Qt.vector3d(0.0140, 0.0024, 0.0036)
            source: "#Cube"
            materials: [trimMat]
        }
        // Illuminated Digital Instrument Cluster & Speedometer
        Model {
            position: Qt.vector3d(0.36, 0.86, -0.62)
            eulerRotation.x: 20
            scale: Qt.vector3d(0.0022, 0.0010, 0.0005)
            source: "#Cube"
            materials: [nitroGlowMat]
        }
        // Center Rearview Mirror
        Model {
            position: Qt.vector3d(0, 1.12, -0.70)
            scale: Qt.vector3d(0.0026, 0.0007, 0.0005)
            source: "#Cube"
            materials: [rimMat]
        }
        // 3-Spoke Sports Steering Wheel (RHD: X = +0.36m, Rotates dynamically with car steering)
        Node {
            position: Qt.vector3d(0.36, 0.86, -0.48)
            eulerRotation.x: 24
            eulerRotation.z: carRoot.steerAngleDeg * 3.4
            Model {
                source: "#Cylinder"
                scale: Qt.vector3d(0.0028, 0.0003, 0.0028)
                eulerRotation.x: 90
                materials: [trimMat]
            }
            Model {
                source: "#Cube"
                scale: Qt.vector3d(0.0024, 0.0004, 0.0004)
                materials: [rimMat]
            }
            Model {
                source: "#Cube"
                scale: Qt.vector3d(0.0004, 0.0024, 0.0004)
                materials: [rimMat]
            }
        }
        // Side glass strips
        Model {
            position: Qt.vector3d(-0.745, 0.93, 0.22)
            scale: Qt.vector3d(0.0002, 0.0032, 0.0165)
            source: "#Cube"
            materials: [glassMat]
        }
        Model {
            position: Qt.vector3d(0.745, 0.93, 0.22)
            scale: Qt.vector3d(0.0002, 0.0032, 0.0165)
            source: "#Cube"
            materials: [glassMat]
        }

        // GT Rear Spoiler Wing
        Model {
            position: Qt.vector3d(-0.55, 0.85, 1.82)
            scale: Qt.vector3d(0.0006, 0.0034, 0.0014)
            source: "#Cube"
            materials: [trimMat]
        }
        Model {
            position: Qt.vector3d(0.55, 0.85, 1.82)
            scale: Qt.vector3d(0.0006, 0.0034, 0.0014)
            source: "#Cube"
            materials: [trimMat]
        }
        Model {
            position: Qt.vector3d(0, 1.03, 1.85)
            eulerRotation.x: 8
            scale: Qt.vector3d(0.0172, 0.0005, 0.0032)
            source: "#Cube"
            materials: [trimMat]
            castsShadows: carRoot.castsShadows
        }

        // Front splitter & rear diffuser
        Model {
            position: Qt.vector3d(0, 0.16, -2.01)
            scale: Qt.vector3d(0.0184, 0.0012, 0.0022)
            source: "#Cube"
            materials: [trimMat]
        }
        Model {
            position: Qt.vector3d(0, 0.20, 2.01)
            scale: Qt.vector3d(0.0184, 0.0018, 0.0020)
            source: "#Cube"
            materials: [trimMat]
        }

        // Headlights & Taillights
        Model {
            position: Qt.vector3d(-0.64, 0.52, -2.005)
            scale: Qt.vector3d(0.0030, 0.0012, 0.0005)
            source: "#Cube"
            materials: [headlightMat]
        }
        Model {
            position: Qt.vector3d(0.64, 0.52, -2.005)
            scale: Qt.vector3d(0.0030, 0.0012, 0.0005)
            source: "#Cube"
            materials: [headlightMat]
        }
        Model {
            position: Qt.vector3d(-0.62, 0.56, 2.008)
            scale: Qt.vector3d(0.0034, 0.0012, 0.0005)
            source: "#Cube"
            materials: [taillightMat]
        }
        Model {
            position: Qt.vector3d(0.62, 0.56, 2.008)
            scale: Qt.vector3d(0.0034, 0.0012, 0.0005)
            source: "#Cube"
            materials: [taillightMat]
        }

        // Twin Nitro Boost Flames
        Model {
            visible: carRoot.nitroActive
            position: Qt.vector3d(-0.42, 0.22, 2.35)
            eulerRotation.x: 90
            scale: Qt.vector3d(0.0018, 0.0075, 0.0018)
            source: "#Cone"
            materials: [nitroGlowMat]
        }
        Model {
            visible: carRoot.nitroActive
            position: Qt.vector3d(0.42, 0.22, 2.35)
            eulerRotation.x: 90
            scale: Qt.vector3d(0.0018, 0.0075, 0.0018)
            source: "#Cone"
            materials: [nitroGlowMat]
        }
    }

    // 4 Wheels (radius 0.31m -> y = 0.31m sits directly on road surface y = 0.0)
    component RaceWheel : Node {
        property vector3d wheelPos
        property real steerY: 0.0
        property bool isLeft: true
        visible: !carRoot.hideBodyForHoodCam
        position: wheelPos
        eulerRotation.y: steerY

        Node {
            eulerRotation.x: -carRoot.wheelRollDeg
            Model {
                source: "#Cylinder"
                scale: Qt.vector3d(0.0062, 0.0023, 0.0062)
                eulerRotation.z: 90
                materials: [tyreMat]
                castsShadows: carRoot.castsShadows
                receivesShadows: true
            }
            Model {
                position: Qt.vector3d(isLeft ? -0.105 : 0.105, 0, 0)
                source: "#Cylinder"
                scale: Qt.vector3d(0.0044, 0.0003, 0.0044)
                eulerRotation.z: 90
                materials: [rimMat]
            }
        }
    }

    RaceWheel { wheelPos: Qt.vector3d(-0.86, 0.31, -1.20); steerY: -carRoot.steerAngleDeg; isLeft: true }
    RaceWheel { wheelPos: Qt.vector3d( 0.86, 0.31, -1.20); steerY: -carRoot.steerAngleDeg; isLeft: false }
    RaceWheel { wheelPos: Qt.vector3d(-0.86, 0.31,  1.20); steerY: 0.0; isLeft: true }
    RaceWheel { wheelPos: Qt.vector3d( 0.86, 0.31,  1.20); steerY: 0.0; isLeft: false }
}
