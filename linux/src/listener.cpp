#include "listener.hpp"

#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <map>
#include <stdexcept>
#include <utility>

namespace fd {

MavListener::MavListener(int port) {
  socket_ = ::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  address.sin_port = htons(uint16_t(port));
  if (socket_ < 0 || ::bind(socket_, reinterpret_cast<sockaddr*>(&address), sizeof address) < 0) {
    const std::string reason = std::strerror(errno);
    if (socket_ >= 0) ::close(socket_);
    throw std::runtime_error("Could not listen on UDP port " + std::to_string(port) + ": " + reason);
  }
  thread_ = std::thread([this] { run(); });
}

MavListener::~MavListener() {
  stop_ = true;
  thread_.join();
  ::close(socket_);
}

void MavListener::run() {
  std::map<std::pair<uint32_t, uint16_t>, MavParser> parsers;  // one per sender
  std::vector<uint8_t> bytes(65536);
  while (!stop_) {
    pollfd p{socket_, POLLIN, 0};
    if (::poll(&p, 1, 100) <= 0) continue;
    sockaddr_in from{};
    socklen_t length = sizeof from;
    const ssize_t n = ::recvfrom(socket_, bytes.data(), bytes.size(), 0,
                                 reinterpret_cast<sockaddr*>(&from), &length);
    if (n <= 0) continue;
    const double t = now();
    std::lock_guard lock(mutex_);
    parsers[{from.sin_addr.s_addr, from.sin_port}].feed(bytes.data(), size_t(n), [&](MavFrame&& f) {
      if (log_.is_open()) {
        const uint64_t us = uint64_t(t * 1e6);
        for (int shift = 56; shift >= 0; shift -= 8) log_.put(char(us >> shift));
        log_.write(reinterpret_cast<const char*>(f.raw.data()), long(f.raw.size()));
      }
      queue_.push_back({t, std::move(f)});
    });
  }
}

std::vector<MavPacket> MavListener::drain() {
  std::lock_guard lock(mutex_);
  return std::exchange(queue_, {});
}

std::string MavListener::startRecording(const std::string& path) {
  std::lock_guard lock(mutex_);
  log_.open(path, std::ios::binary);
  logPath_ = path;
  return log_ ? "" : "Could not write " + path;
}

std::string MavListener::stopRecording() {
  std::lock_guard lock(mutex_);
  log_.close();
  const bool ok = bool(log_);
  log_.clear();
  return ok ? "" : "Could not finish writing " + logPath_;
}

}  // namespace fd
