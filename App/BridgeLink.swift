#if os(iOS)
import SwiftUI
import Foundation

@MainActor
final class BridgeLink: ObservableObject {
    @Published private(set) var sample: Odometry?
    @Published private(set) var trail = Trail()
    @Published private(set) var status = "Disconnected"
    @Published private(set) var active = false
    @Published private(set) var readings = [Instrument:Reading]()
    @Published private(set) var stale = Set<Instrument>()
    @Published private(set) var roundTripMS: Int?
    private var retry: Task<Void, Never>?
    private var failures = 0
    private var socket: URLSessionWebSocketTask?
    private var watchdog: Task<Void, Never>?
    private var lastPacket = ContinuousClock.now

    func stop(_ message: String = "Disconnected") {
        retry?.cancel()
        retry = nil
        readings.removeAll()
        stale.removeAll()
        roundTripMS = nil
        watchdog?.cancel()
        watchdog = nil
        socket?.cancel(with:.goingAway,reason:nil)
        socket = nil
        active = false
        sample = nil
        trail = Trail()
        status = message
    }

    func start(_ address: String, _ topic: String) {
        failures = 0
        connect(address,topic)
    }

    private func recover(_ message: String, _ address: String, _ topic: String) {
        stop(message)
        guard failures < 4 else { return }
        let delay = 1 << failures
        failures += 1
        active = true
        status = message + " Retrying in \(delay)s…"
        retry = Task { [weak self] in
            do { try await Task.sleep(for:.seconds(delay)) } catch { return }
            guard !Task.isCancelled else { return }
            self?.retry = nil
            self?.connect(address,topic)
        }
    }

    private func connect(_ address: String, _ topic: String) {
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
            var pingTime = ContinuousClock.now
            while !Task.isCancelled {
                try? await Task.sleep(for:.milliseconds(250))
                guard let self, self.socket === task else { return }
                let now = ProcessInfo.processInfo.systemUptime
                let expired = Set(self.readings.compactMap { key, value in
                    now - value.received > 5 ? key : nil
                })
                if expired != self.stale { self.stale = expired }
                if pingTime.duration(to:.now) >= .seconds(3) {
                    pingTime = .now
                    self.roundTripMS = nil
                    task.sendPing { [weak self] error in
                        let elapsed = ProcessInfo.processInfo.systemUptime - now
                        guard error == nil, elapsed < 3 else { return }
                        Task { @MainActor in
                            guard let self, self.socket === task else { return }
                            self.roundTripMS = Int((elapsed*1000).rounded())
                        }
                    }
                }
                let age = self.lastPacket.duration(to:.now)
                if age > .seconds(12) {
                    self.recover("No odometry. Check the topic and NED frame.",address,topic)
                    return
                }
                if age > .seconds(2), self.sample != nil {
                    self.sample = nil
                    self.trail = Trail()
                    self.status = "Stale telemetry · waiting for data"
                }
            }
        }
        Task { [weak self] in
            do {
                let directory = String(topic.prefix(through:topic.lastIndex(of:"/")!))
                var subscriptions = [Int:UInt32]()
                var layouts = [Int:HealthLayout]()
                while true {
                    let message = try await task.receive()
                    guard let self, self.socket === task else { return }
                    switch message {
                    case .string(let text):
                        guard let event = try JSONSerialization.jsonObject(with:Data(text.utf8)) as? [String:Any],
                              let op = event["op"] as? String else { continue }
                        if op == "serverInfo" {
                            self.status = "Waiting for "+topic
                        } else if op == "advertise", let channels = event["channels"] as? [[String:Any]] {
                            for entry in channels {
                                guard let name = entry["topic"] as? String,
                                      let id = entry["id"] as? UInt32,
                                      let schema = entry["schemaName"] as? String,
                                      entry["encoding"] as? String == "cdr",
                                      schema.hasPrefix("px4_msgs/"),
                                      let type = schema.split(separator:"/").last else { continue }
                                let sub: Int
                                if name == topic {
                                    guard type == "VehicleOdometry", subscriptions[1] == nil else { continue }
                                    sub = 1
                                    self.status = "Subscribed · waiting for odometry"
                                } else {
                                    guard name.hasPrefix(directory), !name.dropFirst(directory.count).contains("/"),
                                          let kind = Instrument.allCases.first(where:{ $0.accepts(name,String(type)) }),
                                          subscriptions[kind.rawValue] == nil,
                                          let definition = entry["schema"] as? String,
                                          let layout = HealthLayout(kind,schema:String(type),definition:definition)
                                          else { continue }
                                    sub = kind.rawValue
                                    layouts[sub] = layout
                                }
                                subscriptions[sub] = id
                                try await task.send(.string(#"{"op":"subscribe","subscriptions":[{"id":\#(sub),"channelId":\#(id)}]}"#))
                                guard self.socket === task else { return }
                            }
                        } else if op == "unadvertise", let ids = event["channelIds"] as? [UInt32] {
                            for (sub,id) in subscriptions where ids.contains(id) {
                                if sub == 1 {
                                    self.recover("Odometry topic disappeared.",address,topic)
                                    return
                                }
                                try await task.send(.string(#"{"op":"unsubscribe","subscriptionIds":[\#(sub)]}"#))
                                guard self.socket === task else { return }
                                subscriptions[sub] = nil
                                if let layout = layouts.removeValue(forKey:sub) {
                                    self.readings[layout.kind] = nil
                                    self.stale.remove(layout.kind)
                                }
                            }
                        }
                    case .data(let data):
                        guard data.count >= 17, data.count < 4096 else { continue }
                        let bytes = Array(data)
                        guard bytes[0] == 1, bytes[2...4].allSatisfy({ $0 == 0 }) else { continue }
                        let sub = Int(bytes[1])
                        guard subscriptions[sub] != nil else { continue }
                        if sub == 1, let reading = Odometry(bytes,subscription:1) {
                            self.failures = 0
                            self.lastPacket = .now
                            self.sample = reading
                            if let p = reading.location {
                                self.trail.record(p,at:ProcessInfo.processInfo.systemUptime)
                            } else { self.trail = Trail() }
                        } else if let layout = layouts[sub] {
                            self.readings[layout.kind] = layout.decode(bytes,at:ProcessInfo.processInfo.systemUptime)
                            self.stale.remove(layout.kind)
                        }
                    @unknown default: continue
                    }
                }
            } catch {
                guard let self, self.socket === task else { return }
                self.recover(error.localizedDescription,address,topic)
            }
        }
    }
}
#endif
