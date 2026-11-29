import QtQuick
import QtQuick3D

Item {
    id: vpRoot
    clip: true

    required property Node worldRoot
    required property var vehicle
    required property var opponent
    required property var routeMgr
    required property var raceMgr
    required property SceneEnvironment sharedEnv

    View3D {
        id: playerView3d
        anchors.fill: parent
        importScene: vpRoot.worldRoot
        environment: vpRoot.sharedEnv
        camera: playerCam

        PerspectiveCamera {
            id: playerCam
            position: vpRoot.vehicle
                      ? Qt.vector3d(vpRoot.vehicle.camPosX, vpRoot.vehicle.camPosY, vpRoot.vehicle.camPosZ)
                      : Qt.vector3d(0, 5, 10)
            eulerRotation.y: vpRoot.vehicle ? vpRoot.vehicle.camYaw : 0.0
            eulerRotation.x: vpRoot.vehicle ? vpRoot.vehicle.camPitch : -10.0
            fieldOfView: vpRoot.vehicle ? vpRoot.vehicle.camFov : 68.0
            clipNear: 0.15
            clipFar: 2600.0
            frustumCullingEnabled: true
        }
    }

    RaceHUD {
        vehicle: vpRoot.vehicle
        opponent: vpRoot.opponent
        routeMgr: vpRoot.routeMgr
        raceMgr: vpRoot.raceMgr
    }
}
