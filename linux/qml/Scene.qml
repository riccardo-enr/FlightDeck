import QtQuick
import QtQuick.Controls
import QtQuick3D
import FlightDeck

Rectangle {
    id: root
    property bool topView: false
    property bool follow: false
    property var shown: [true, true, true, true, true, true, true]
    readonly property var t: Session.telemetry
    readonly property var layers: [
        { name: "Actual", color: Theme.accent }, { name: "Reference", color: "#ffffff" },
        { name: "Prediction", color: Theme.predicted }, { name: "MPPI samples", color: Theme.violet },
        { name: "Map found", color: "#6fa8c9" },
        { name: "Spread, unsteered", color: "#ff5c5c" }, { name: "Spread, steered", color: Theme.good }]
    readonly property bool mapped: Session.layers.includes(4) && shown[4]
    readonly property color windColor: "#ff7ad9"
    readonly property bool windy: t.wind !== undefined
    property real yaw: 35
    property real tilt: -32
    readonly property real home: Session.task === "exploration" ? 10 : 17 // rooms are small
    property real distance: home
    property vector3d target: Qt.vector3d(0, 2, 0)

    color: Theme.plot
    clip: true

    Connections {
        target: Session
        enabled: root.follow
        function onFrameChanged() {
            const pose = Session.pose(Session.vehicle)
            if (pose.valid) root.target = pose.position
        }
    }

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
                materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting; diffuseColor: at % 5 ? "#242424" : "#3c3c3c" }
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
                opacity: root.mapped ? 0.15 : 0.55 // the map covers the same walls
                materials: DefaultMaterial { diffuseColor: "#9a9a9a" }
            }
        }
        Model {
            visible: root.mapped
            source: "#Cube"
            instancing: MapInstances {}
            materials: DefaultMaterial {}
        }
        // The wind at the drone: points downwind, 0.3 m long for each m/s.
        Node {
            id: wind
            readonly property var pose: root.t.wind === undefined ? undefined : Session.pose(Session.vehicle)
            readonly property real size: 0.3 * (root.t.wind ?? 0)
            visible: pose?.valid ?? false
            position: visible ? pose.position.plus(Qt.vector3d(0, 1, 0)) : Qt.vector3d(0, 0, 0)
            rotation: root.t.windTurn ?? Qt.quaternion(1, 0, 0, 0)
            Model {
                source: "#Cylinder"; scale: Qt.vector3d(0.0006, wind.size / 100, 0.0006)
                materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting; diffuseColor: root.windColor }
            }
            Model {
                source: "#Cone"; y: wind.size / 2; scale: Qt.vector3d(0.0022, 0.0035, 0.0022)
                materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting; diffuseColor: root.windColor }
            }
        }
        // Steered first: it lies inside the other, which would otherwise hide it.
        Repeater3D {
            model: [6, 5]
            Model {
                id: spread
                required property int modelData
                visible: Session.layers.includes(modelData) && root.shown[modelData]
                source: "#Sphere"
                instancing: CovarianceInstances { steered: spread.modelData === 6 }
                opacity: modelData === 6 ? 0.6 : 0.2
                materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting; diffuseColor: root.layers[spread.modelData].color }
            }
        }
        Repeater3D {
            model: Session.waypoints
            Model {
                required property vector3d modelData
                source: "#Sphere"
                position: modelData
                scale: Qt.vector3d(0.0022, 0.0022, 0.0022)
                materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting; diffuseColor: Theme.good }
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
                Track { owner: flyer.index; layer: 1; tint: flyer.selected ? "#ffffff" : "#6a6a6a"; thickness: 0.016 }
                Track { owner: flyer.index; layer: 0; tint: flyer.selected ? Theme.accent : "#8f7c30"; thickness: 0.032 }
                Track { owner: flyer.index; layer: 2; tint: Theme.predicted; thickness: 0.026 }
                Track { owner: flyer.index; layer: 3; tint: Theme.violet }
                Node {
                    visible: flyer.pose.valid
                    scale: Qt.vector3d(1.5, 1.5, 1.5)
                    position: flyer.pose.valid ? flyer.pose.position : Qt.vector3d(0, 0, 0)
                    rotation: flyer.pose.valid ? flyer.pose.rotation : Qt.quaternion(1, 0, 0, 0)
                    // Drawn larger than an x500 so it can be seen. The orange arm points forward.
                    Model {
                        source: "#Cube"; scale: Qt.vector3d(0.0018, 0.0009, 0.0026)
                        materials: DefaultMaterial { diffuseColor: "#f0f0f0" }
                    }
                    Model {
                        source: "#Cube"; position: Qt.vector3d(0, 0.02, -0.22); scale: Qt.vector3d(0.0005, 0.0004, 0.002)
                        materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting; diffuseColor: Theme.warm }
                    }
                    Repeater3D {
                        model: 4
                        Node {
                            required property int index
                            eulerRotation.y: 45 + index * 90
                            Model {
                                source: "#Cube"; z: 0.17; scale: Qt.vector3d(0.0003, 0.0003, 0.0034)
                                materials: DefaultMaterial { diffuseColor: Theme.muted }
                            }
                            Model {
                                source: "#Cylinder"; z: 0.34; y: 0.04; scale: Qt.vector3d(0.0028, 0.0001, 0.0028)
                                opacity: 0.7
                                materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting; diffuseColor: flyer.selected ? Theme.accent : Theme.muted }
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
                root.follow = false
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
        anchors { left: parent.left; top: parent.top; margins: 4 }
        spacing: 2
        Repeater {
            model: Session.layers
            AbstractButton {
                id: key
                required property int modelData
                readonly property var entry: root.layers[modelData]
                readonly property bool on: root.shown[modelData]
                padding: 5
                hoverEnabled: true
                opacity: on ? 1 : 0.45
                Accessible.name: (on ? "Hide " : "Show ") + entry.name
                onClicked: root.shown = root.shown.map((v, i) => i === modelData ? !v : v)
                contentItem: Row {
                    spacing: 7
                    Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 14; height: 2; color: key.entry.color }
                    Text { text: key.entry.name; color: Theme.text; font { pixelSize: 12; strikeout: !key.on } }
                }
                background: Rectangle { color: key.hovered ? Theme.raised : "transparent"; border.width: key.visualFocus ? 2 : 0; border.color: Theme.text }
            }
        }
    }
    Row {
        anchors { right: parent.right; top: parent.top; margins: 4 }
        spacing: 2
        Btn { text: "Follow"; quiet: true; checked: root.follow; tint: checked ? Theme.text : Theme.muted; onClicked: root.follow = !root.follow }
        Btn { text: "Top view"; quiet: true; checked: root.topView; tint: checked ? Theme.text : Theme.muted; onClicked: root.topView = !root.topView }
        Btn {
            text: "Reset"
            quiet: true
            tint: Theme.muted
            Accessible.name: "Reset the view"
            onClicked: { root.follow = root.topView = false; root.yaw = 35; root.tilt = -32; root.distance = root.home; root.target = Qt.vector3d(0, 2, 0) }
        }
    }

    // Flight instruments over the scene, for the moment at the cursor.
    Rectangle {
        anchors { left: parent.left; bottom: parent.bottom; margins: 8 }
        width: instruments.width + 20
        height: instruments.height + 16
        color: "#d0232323"
        border.color: Theme.line
        Row {
            id: instruments
            anchors.centerIn: parent
            spacing: 14
            HorizonItem {
                width: 104; height: 104
                anchors.verticalCenter: parent.verticalCenter
                roll: root.t.roll ?? 0
                pitch: root.t.pitch ?? 0
                opacity: root.t.roll === undefined ? 0.25 : 1
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 3
                Repeater {
                    model: [["Altitude", "altitude", 2, "m"], ["Speed", "speed", 2, "m/s"], ["Heading", "heading", 0, "°"],
                            ["Roll", "roll", 1, "°"], ["Pitch", "pitch", 1, "°"]]
                        .concat(root.windy ? [["Wind", "wind", 1, "m/s"], ["Wind from", "windFrom", 0, "°"]] : [])
                    Row {
                        required property var modelData
                        readonly property var value: root.t[modelData[1]]
                        Text { width: 66; text: modelData[0]; color: modelData[1] === "wind" ? root.windColor : Theme.muted; font.pixelSize: 12 }
                        Mono {
                            width: 56
                            horizontalAlignment: Text.AlignRight
                            text: value === undefined ? "–" : Theme.fixed(modelData[2] === 0 ? Math.round(value) % 360 : value, modelData[2])
                            font.pixelSize: 13
                        }
                        Text { width: 30; leftPadding: 5; text: modelData[3]; color: Theme.muted; font.pixelSize: 12 }
                    }
                }
            }
        }
    }
    Text {
        anchors { right: parent.right; bottom: parent.bottom; margins: 8 }
        text: "Click the path to jump there"
        color: Theme.muted
        font.pixelSize: 11
    }
}
