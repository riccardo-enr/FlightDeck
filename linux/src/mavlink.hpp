// Read-only MAVLink input: UDP listener, .tlog recording and .tlog replay.
//
// Decodes the handful of messages FlightDeck shows. Nothing is ever sent, not even a heartbeat.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "dataset.hpp"

namespace fd {

struct MavFrame {
  uint8_t sequence = 0, system = 0, component = 0;
  uint32_t message = 0;
  std::array<uint8_t, 255> payload{};  // zero-filled past the received length
  std::vector<uint8_t> raw;
};

// Splits a byte stream into checksummed frames. Handles MAVLink 1 and 2, signed or not.
class MavParser {
 public:
  void feed(const uint8_t* data, size_t size, const std::function<void(MavFrame&&)>& onFrame);

 private:
  std::vector<uint8_t> buffer_;
};

// Turns frames into telemetry. Keep one per dataset.
class MavDecoder {
 public:
  void apply(const MavFrame& frame, double receivedAt, Dataset& data);

 private:
  struct System {
    bool haveClock = false;
    double clockOffset = 0, lastBoot = 0, lastPosition = -1e9;
    int sequence = -1;
    long received = 0, lost = 0;
    double lossSince = 0;
  };
  double stamp(System& s, uint32_t bootMs, double receivedAt);
  std::map<int, System> systems_;
};

struct MavPacket { double t; MavFrame frame; };

class MavListener {
 public:
  explicit MavListener(int port);  // throws std::runtime_error if the port is taken
  ~MavListener();
  std::vector<MavPacket> drain();
  std::string startRecording(const std::string& path);  // "" on success
  std::string stopRecording();

 private:
  void run();
  int socket_ = -1;
  std::atomic<bool> stop_{false};
  std::mutex mutex_;
  std::vector<MavPacket> queue_;
  std::ofstream log_;
  std::string logPath_;
  std::thread thread_;
};

std::shared_ptr<Dataset> loadTlog(const std::string& path, std::string& error);

}  // namespace fd
