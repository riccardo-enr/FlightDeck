#if os(iOS)
import Network
import SwiftUI

@MainActor
final class MAVListener: ObservableObject {
    @Published private(set) var telemetry = MAVTelemetry()
    @Published private(set) var status = "Ready"
    @Published private(set) var active = false
    private var listener: NWListener?
    private var peers = [ObjectIdentifier:NWConnection]()
    private var watchdog: Task<Void,Never>?
    private var system: UInt8 = 1

    func start(port: String, systemID: String) {
        stop()
        guard let number = UInt16(port), number > 0, let endpoint = NWEndpoint.Port(rawValue:number),
              let id = UInt8(systemID), id > 0 else {
            status = "Enter port 1–65535 and system ID 1–255."
            return
        }
        do {
            let server = try NWListener(using:.udp,on:endpoint)
            system = id
            listener = server
            active = true
            status = "Opening UDP port…"
            server.stateUpdateHandler = { [weak self, weak server] state in
                Task { @MainActor in
                    guard let self, let server, self.listener === server else { return }
                    switch state {
                    case .ready: self.status = "Listening on UDP \(number) · SYS \(id)"
                    case .failed(let error): self.stop(error.localizedDescription)
                    case .waiting(let error): self.status = error.localizedDescription
                    default: break
                    }
                }
            }
            server.newConnectionHandler = { [weak self, weak server] connection in
                Task { @MainActor in
                    guard let self, let server, self.listener === server, self.peers.count < 16 else {
                        connection.cancel()
                        return
                    }
                    self.accept(connection)
                }
            }
            server.start(queue:.main)
            watchdog = Task { [weak self] in
                while !Task.isCancelled {
                    do { try await Task.sleep(for:.milliseconds(250)) } catch { return }
                    guard let self else { return }
                    if self.telemetry.receiving {
                        self.telemetry.expire(at:ProcessInfo.processInfo.systemUptime)
                    }
                }
            }
        } catch { stop(error.localizedDescription) }
    }

    private func accept(_ peer: NWConnection) {
        let key = ObjectIdentifier(peer)
        peers[key] = peer
        peer.stateUpdateHandler = { [weak self, weak peer] state in
            switch state {
            case .failed, .cancelled:
                Task { @MainActor in
                    guard let peer, self?.peers[key] === peer else { return }
                    self?.peers[key] = nil
                    peer.cancel()
                }
            default: break
            }
        }
        peer.start(queue:.main)
        receive(peer)
    }

    private func receive(_ peer: NWConnection) {
        peer.receiveMessage { [weak self, weak peer] data, _, _, error in
            Task { @MainActor in
                guard let self, let peer, self.peers[ObjectIdentifier(peer)] === peer else { return }
                if let data, !data.isEmpty {
                    self.telemetry.receive(Array(data),system:self.system,at:ProcessInfo.processInfo.systemUptime)
                }
                if error == nil { self.receive(peer) } else { peer.cancel() }
            }
        }
    }

    func stop(_ message: String = "Stopped") {
        watchdog?.cancel()
        watchdog = nil
        listener?.cancel()
        listener = nil
        for peer in peers.values { peer.cancel() }
        peers.removeAll()
        active = false
        telemetry = MAVTelemetry()
        status = message
    }
}
#endif
