#if os(iOS)
import SwiftUI
import Foundation

@MainActor
final class BridgeLink: ObservableObject {
    @Published private(set) var sample: Odometry?
    @Published private(set) var status = "Disconnected"
    @Published private(set) var active = false
    private var socket: URLSessionWebSocketTask?
    private var watchdog: Task<Void, Never>?
    private var lastPacket = ContinuousClock.now

    func stop(_ message: String = "Disconnected") {
        watchdog?.cancel()
        watchdog = nil
        socket?.cancel(with:.goingAway,reason:nil)
        socket = nil
        active = false
        sample = nil
        status = message
    }

    func start(_ address: String, _ topic: String) {
        stop()
        guard let url = URL(string:address), ["ws","wss"].contains(url.scheme?.lowercased() ?? ""),
              let host = url.host, !host.isEmpty, url.user == nil, url.password == nil,
              topic.hasPrefix("/"), topic.count > 1 else {
            status = "Check the WebSocket URL and topic name."
            return
        }
        let task = URLSession.shared.webSocketTask(with:url,protocols:["foxglove.websocket.v1"])
        task.maximumMessageSize = 16*1024*1024
        socket = task
        active = true
        status = "Connecting…"
        lastPacket = .now
        task.resume()
        watchdog = Task { [weak self] in
            while !Task.isCancelled {
                try? await Task.sleep(for:.milliseconds(250))
                guard let self, self.socket === task else { return }
                let age = self.lastPacket.duration(to:.now)
                if age > .seconds(12) {
                    self.stop("No valid data. Check the bridge, topic and NED frame.")
                    return
                }
                if age > .seconds(2), self.sample != nil {
                    self.sample = nil
                    self.status = "Stale telemetry · waiting for data"
                }
            }
        }
        Task { [weak self] in
            do {
                var channel: UInt32?
                while true {
                    let message = try await task.receive()
                    guard let self, self.socket === task else { return }
                    switch message {
                    case .string(let text):
                        guard let event = try JSONSerialization.jsonObject(with:Data(text.utf8)) as? [String:Any],
                              let op = event["op"] as? String else { continue }
                        if op == "serverInfo" {
                            self.status = "Waiting for "+topic
                        } else if op == "advertise", channel == nil,
                                  let channels = event["channels"] as? [[String:Any]],
                                  let match = channels.first(where:{ $0["topic"] as? String == topic }),
                                  let id = match["id"] as? UInt32 {
                            guard match["encoding"] as? String == "cdr",
                                  let schema = match["schemaName"] as? String,
                                  ["px4_msgs/msg/VehicleOdometry","px4_msgs/VehicleOdometry"].contains(schema) else {
                                self.stop("Expected px4_msgs/VehicleOdometry in CDR format.")
                                return
                            }
                            channel = id
                            self.status = "Subscribed · waiting for odometry"
                            try await task.send(.string(#"{"op":"subscribe","subscriptions":[{"id":1,"channelId":\#(id)}]}"#))
                        } else if op == "unadvertise", let channel,
                                  let ids = event["channelIds"] as? [UInt32], ids.contains(channel) {
                            self.stop("Odometry topic disappeared. Reconnect when available.")
                            return
                        }
                    case .data(let data):
                        guard channel != nil, data.count < 1024,
                              let reading = Odometry(Array(data),subscription:1) else { continue }
                        self.lastPacket = .now
                        self.sample = reading
                    @unknown default: continue
                    }
                }
            } catch {
                guard let self, self.socket === task else { return }
                self.stop(error.localizedDescription)
            }
        }
    }
}
#endif
