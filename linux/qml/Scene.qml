import QtQuick
import QtQuick3D
import FlightDeck

Rectangle {
    id: root
    property bool topView: false
    property var shown: [true, true, true, true]
    readonly property var layers: [
        { name: "Actual", color: "#38dbff" }, { name: "Reference", color: "#ffffff" },
        { name: "Prediction", color: "#ffab30" }, { name: "MPPI samples", color: "#b45cff" }]
    property real yaw: 35
    property real tilt: -32
    property real distance: 17
    property vector3d target: Qt.vector3d(0, 2, 0)

    radius: 16
    color: "#0a1119"
    clip: true

    component Track: Model {
        id: track
        property int owner: 0
        property int layer: 0
        property color tint: "white"
        property real thickness: 0.03
        visible: root.shown[layer]
        geometry: TrackGeometry { vehicle: track.owner; layer: track.layer; radius: track.thickness }
        materials: DefaultMaterial {
            lighting: DefaultMaterial.NoLighting
            diffuseColor: track.tint
            cullMode: Material.NoCulling
        }
        opacity: layer === 3 ? 0.55 : 1
    }

    View3D {
        id: view
        anchors.fill: parent
        environment: SceneEnvironment {
            backgroundMode: SceneEnvironment.Color
            clearColor: root.color
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: SceneEnvironment.High
        }
        camera: camera
        Node {
            position: root.target
            eulerRotation: root.topView ? Qt.vector3d(-90, 0, 0) : Qt.vector3d(root.tilt, root.yaw, 0)
            PerspectiveCamera { id: camera; z: root.distance; clipNear: 0.1; clipFar: 2000 }
        }
        DirectionalLight { eulerRotation: Qt.vector3d(-50, 30, 0); ambientColor: "#707070" }

        // One-metre ground grid, with a brighter line every five.
        Repeater3D {
            model: 82
            Model {
                required property int index
                readonly property bool alongEast: index < 41
                readonly property int at: index % 41 - 20
                source: "#Cube"
                position: alongEast ? Qt.vector3d(0, 0, at) : Qt.vector3d(at, 0, 0)
                scale: alongEast ? Qt.vector3d(0.4, 0.00004, 0.00016) : Qt.vector3d(0.00016, 0.00004, 0.4)
                materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting; diffuseColor: at % 5 ? "#15202b" : "#2b3d4e" }
            }
        }
        Repeater3D {
            model: Session.obstacles
            Model {
                required property var modelData
                source: modelData.shape
                position: modelData.position
                scale: modelData.size.times(0.01) // built-in shapes are 100 units wide
                eulerRotation.y: modelData.yaw
                opacity: 0.55
                materials: DefaultMaterial { diffuseColor: "#ffab30" }
            }
        }
        Repeater3D {
            model: Session.waypoints
            Model {
                required property vector3d modelData
                source: "#Sphere"
                position: modelData
                scale: Qt.vector3d(0.0022, 0.0022, 0.0022)
                materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting; diffuseColor: "#4fe8ab" }
            }
        }
        Repeater3D {
            model: Session.vehicles.length
            Node {
                id: flyer
                required property int index
                readonly property bool selected: index === Session.vehicle
                property var pose: Session.pose(index)
                Connections {
                    target: Session
                    function onFrameChanged() { flyer.pose = Session.pose(flyer.index) }
                }
                Track { owner: flyer.index; layer: 1; tint: flyer.selected ? "#ffffff" : "#5d6a76"; thickness: 0.016 }
                Track { owner: flyer.index; layer: 0; tint: flyer.selected ? "#38dbff" : "#2a7d91"; thickness: 0.032 }
                Track { owner: flyer.index; layer: 2; tint: "#ffab30"; thickness: 0.026 }
                Track { owner: flyer.index; layer: 3; tint: "#b45cff" }
                Node {
                    visible: flyer.pose.valid
                    scale: Qt.vector3d(1.5, 1.5, 1.5)
                    position: flyer.pose.valid ? flyer.pose.position : Qt.vector3d(0, 0, 0)
                    rotation: flyer.pose.valid ? flyer.pose.rotation : Qt.quaternion(1, 0, 0, 0)
                    // Drawn larger than an x500 so it can be seen. The amber arm points forward.
                    Model {
                        source: "#Cube"; scale: Qt.vector3d(0.0018, 0.0009, 0.0026)
                        materials: DefaultMaterial { diffuseColor: "#e8f3fa" }
                    }
                    Model {
                        source: "#Cube"; position: Qt.vector3d(0, 0.02, -0.22); scale: Qt.vector3d(0.0005, 0.0004, 0.002)
                        materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting; diffuseColor: "#ffab30" }
                    }
                    Repeater3D {
                        model: 4
                        Node {
                            required property int index
                            eulerRotation.y: 45 + index * 90
                            Model {
                                source: "#Cube"; z: 0.17; scale: Qt.vector3d(0.0003, 0.0003, 0.0034)
                                materials: DefaultMaterial { diffuseColor: "#91a6ba" }
                            }
                            Model {
                                source: "#Cylinder"; z: 0.34; y: 0.04; scale: Qt.vector3d(0.0028, 0.0001, 0.0028)
                                opacity: 0.7
                                materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting; diffuseColor: flyer.selected ? "#38dbff" : "#91a6ba" }
                            }
                        }
                    }
                }
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property point last
        property bool dragged: false
        onPressed: mouse => { last = Qt.point(mouse.x, mouse.y); dragged = false }
        onPositionChanged: mouse => {
            const dx = mouse.x - last.x, dy = mouse.y - last.y
            if (!dragged && Math.abs(dx) + Math.abs(dy) < 4) return
            dragged = true
            last = Qt.point(mouse.x, mouse.y)
            if (mouse.buttons & Qt.RightButton || root.topView) {
                const scale = root.distance / height
                root.target = root.target.minus(camera.right.times(dx * scale)).plus(camera.up.times(dy * scale))
            } else {
                root.yaw -= dx * 0.3
                root.tilt = Math.max(-89, Math.min(5, root.tilt - dy * 0.3))
            }
        }
        onReleased: mouse => {
            if (!dragged && mouse.button === Qt.LeftButton)
                Session.pick(view.mapTo3DScene(Qt.vector3d(mouse.x, mouse.y, 0)),
                             view.mapTo3DScene(Qt.vector3d(mouse.x, mouse.y, 10)))
        }
        onWheel: wheel => { root.distance = Math.max(1, Math.min(300, root.distance * Math.pow(0.999, wheel.angleDelta.y))) }
    }

    Row {
        anchors { left: parent.left; top: parent.top; margins: 12 }
        spacing: 6
        Repeater {
            model: root.layers
            Pill {
                required property int index
                required property var modelData
                text: "● " + modelData.name
                tint: root.shown[index] ? modelData.color : "#53616e"
                onClicked: root.shown = root.shown.map((v, i) => i === index ? !v : v)
                Accessible.name: (root.shown[index] ? "Hide " : "Show ") + modelData.name
            }
        }
    }
    Pill {
        anchors { right: parent.right; top: parent.top; margins: 12 }
        text: root.topView ? "Orbit view" : "Top view"
        tint: "#38dbff"
        onClicked: root.topView = !root.topView
    }
    Text {
        anchors { left: parent.left; bottom: parent.bottom; margins: 14 }
        text: "Click a path to jump to that moment"
        color: "#91a6ba"
        font.pixelSize: 12
        visible: Session.vehicles.length > 0
    }
    Column {
        anchors.centerIn: parent
        spacing: 8
        visible: Session.vehicles.length === 0
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Waiting for a vehicle"
            color: "white"
            font { pixelSize: 20; bold: true }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Session.source === "mavlink" ? "Listening for MAVLink over UDP" : "Listening for PX4 topics on ROS 2"
            color: "#91a6ba"
            font.pixelSize: 14
        }
    }
}
