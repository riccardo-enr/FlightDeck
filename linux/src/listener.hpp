// Receives MAVLink over UDP and records it to .tlog. Nothing is ever sent, not even a heartbeat.
#pragma once

#include <atomic>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "mavlink.hpp"

namespace fd {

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

}  // namespace fd
