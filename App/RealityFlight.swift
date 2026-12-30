#if os(iOS)
import SwiftUI
import RealityKit
import UIKit
import simd

private extension Point3 {
    var vector: SIMD3<Float> { SIMD3(Float(x),Float(y),Float(z)) }
}

// Non-AR scene. No camera feed, motion tracking or camera permissions.
struct RealityFlight: UIViewRepresentable {
    let scene: FlightScene
    let angle: Double
    let top: Bool
    let zoom: Double
    let shown: [Bool]

    func makeCoordinator() -> Renderer { Renderer() }

    func makeUIView(context: Context) -> ARView {
        let view = ARView(frame:.zero,cameraMode:.nonAR,automaticallyConfigureSession:false)
        view.environment.background = .color(UIColor(panel))
        view.scene.addAnchor(context.coordinator.root)
        return view
    }

    func updateUIView(_ uiView: ARView, context: Context) {
        context.coordinator.draw(self)
    }

    @MainActor final class Renderer {
        let root = AnchorEntity(world:SIMD3<Float>.zero)
        let camera = PerspectiveCamera()
        let craft = Entity()
        let box = MeshResource.generateBox(size:1)
        let ball = MeshResource.generateSphere(radius:0.22)
        var pools = Array(repeating:[ModelEntity](),count:4)
        var markers = [ModelEntity]()
        var blocks = [ModelEntity]()

        init() {
            camera.camera.fieldOfViewInDegrees = 42
            root.addChild(camera)
            root.addChild(craft)
            let grid = UIColor(red:0.15,green:0.18,blue:0.21,alpha:1)
            for i in -6...6 {
                let v = Float(i*2)
                part(root,grid,[v,-4,0],[0.022,0.022,24])
                part(root,grid,[0,-4,v],[24,0.022,0.022])
            }
            part(craft,UIColor(ice),.zero,[0.58,0.35,1.1])
            part(craft,.white,[0,0.04,-0.58],[0.38,0.18,0.12])
            for side: Float in [-1,1] {
                let arm = part(craft,.lightGray,.zero,[2.45,0.14,0.12])
                arm.orientation = simd_quatf(angle:side * .pi/4,axis:[0,1,0])
                for end: Float in [-1,1] {
                    let center: SIMD3<Float> = [side*0.85,0.1,end*0.85]
                    part(craft,.darkGray,center,[0.28,0.38,0.28])
                    let rotor = ModelEntity(mesh:.generateSphere(radius:0.42),
                        materials:[UnlitMaterial(color:end < 0 ? UIColor(ice) : .white)])
                    rotor.position = center + SIMD3<Float>(0,0.23,0)
                    rotor.scale = [1,0.09,1]
                    craft.addChild(rotor)
                }
            }
        }

        @discardableResult
        func part(_ parent: Entity,_ color: UIColor,_ point: SIMD3<Float>,_ size: SIMD3<Float>) -> ModelEntity {
            let item = ModelEntity(mesh:box,materials:[UnlitMaterial(color:color)])
            item.position = point
            item.scale = size
            parent.addChild(item)
            return item
        }

        func draw(_ input: RealityFlight) {
            let scene = input.scene
            let tilt = input.top ? Double.pi/2 : 0.59
            let az = input.angle
            let radius = 43/input.zoom // far enough for the figure to fit a phone's width
            camera.position = SIMD3(Float(radius*cos(tilt)*sin(az)),Float(radius*sin(tilt)),Float(radius*cos(tilt)*cos(az)))
            camera.orientation = simd_quatf(angle:Float(az),axis:[0,1,0]) *
                                 simd_quatf(angle:Float(-tilt),axis:[1,0,0])
            craft.position = scene.drone.vector
            let radians = Float.pi/180
            craft.orientation = simd_quatf(angle:Float(-scene.yaw)*radians,axis:[0,1,0]) *
                                simd_quatf(angle:Float(scene.pitch)*radians,axis:[1,0,0]) *
                                simd_quatf(angle:Float(-scene.roll)*radians,axis:[0,0,1])

            for i in scene.gates.indices {
                if markers.count <= i {
                    let marker = ModelEntity(mesh:ball,materials:[UnlitMaterial(color:.white)])
                    root.addChild(marker)
                    markers.append(marker)
                }
                markers[i].position = scene.gates[i].vector
            }
            for i in scene.obstacles.indices where blocks.count <= i {
                let o = scene.obstacles[i].vector
                blocks.append(part(root,UIColor(amber),[o.x,(o.y-4)/2,o.z],[2,o.y+4,2]))
            }

            // Reuse unit boxes across updates instead of rebuilding meshes each frame.
            let widths: [Float] = [0.16,0.07,0.14,0.04]
            for i in pools.indices {
                var used = 0
                if i < scene.layers.count && input.shown[i] {
                    for path in scene.layers[i] {
                        for (a,b) in zip(path,path.dropFirst()) {
                            let delta = b.vector-a.vector
                            let length = simd_length(delta)
                            guard length > 0.0001 else { continue }
                            if pools[i].count <= used {
                                let segment = part(root,UIColor(pathColors[i]),.zero,SIMD3<Float>(repeating:1))
                                pools[i].append(segment)
                            }
                            let item = pools[i][used]
                            item.isEnabled = true
                            item.scale = [widths[i],widths[i],length+0.01]
                            item.orientation = simd_quatf(from:SIMD3<Float>(0,0,1),to:delta/length)
                            item.position = (a.vector+b.vector)/2
                            used += 1
                        }
                    }
                }
                for j in used..<pools[i].count { pools[i][j].isEnabled = false }
            }
        }
    }
}
#endif
