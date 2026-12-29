#include "mavlink.hpp"

#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace fd {

namespace {
enum Id : uint32_t {
  HEARTBEAT = 0, SYS_STATUS = 1, GPS_RAW_INT = 24, ATTITUDE = 30, ATTITUDE_QUATERNION = 31,
  LOCAL_POSITION_NED = 32, ATTITUDE_TARGET = 83, POSITION_TARGET_LOCAL_NED = 85,
  ESTIMATOR_STATUS = 230, ODOMETRY = 331
};

// CRC_EXTRA from the MAVLink common dialect. It ties the checksum to the field layout.
int crcExtra(uint32_t id) {
  switch (id) {
    case HEARTBEAT: return 50;
    case SYS_STATUS: return 124;
    case GPS_RAW_INT: return 24;
    case ATTITUDE: return 39;
    case ATTITUDE_QUATERNION: return 246;
    case LOCAL_POSITION_NED: return 185;
    case ATTITUDE_TARGET: return 22;
    case POSITION_TARGET_LOCAL_NED: return 140;
    case ESTIMATOR_STATUS: return 163;
    case ODOMETRY: return 91;
    default: return -1;
  }
}

uint16_t crc(const uint8_t* p, size_t n, uint8_t extra) {
  uint16_t c = 0xFFFF;
  const auto step = [&c](uint8_t b) {
    uint8_t x = b ^ uint8_t(c & 0xFF);
    x ^= uint8_t(x << 4);
    c = uint16_t((c >> 8) ^ (x << 8) ^ (x << 3) ^ (x >> 4));
  };
  while (n--) step(*p++);
  step(extra);
  return c;
}

template <class T>
T get(const MavFrame& f, size_t offset) {
  T value;
  std::memcpy(&value, f.payload.data() + offset, sizeof value);
  return value;
}
Vec3 vec(const MavFrame& f, size_t offset) {
  return {get<float>(f, offset), get<float>(f, offset + 4), get<float>(f, offset + 8)};
}
std::array<float, 4> quat(const MavFrame& f, size_t o) {
  return {get<float>(f, o), get<float>(f, o + 4), get<float>(f, o + 8), get<float>(f, o + 12)};
}

std::array<float, 4> fromEuler(Vec3 e) {
  const float cr = std::cos(e.x / 2), sr = std::sin(e.x / 2), cp = std::cos(e.y / 2),
              sp = std::sin(e.y / 2), cy = std::cos(e.z / 2), sy = std::sin(e.z / 2);
  return {cr * cp * cy + sr * sp * sy, sr * cp * cy - cr * sp * sy,
          cr * sp * cy + sr * cp * sy, cr * cp * sy - sr * sp * cy};
}

Vec3 rotate(const std::array<float, 4>& q, Vec3 v) {
  const Vec3 u{q[1], q[2], q[3]};
  const auto cross = [](Vec3 a, Vec3 b) {
    return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
  };
  const Vec3 t = cross(u, v) * 2;
  return v + t * q[0] + cross(u, t);
}

std::string modeName(uint8_t autopilot, uint32_t custom) {
  if (autopilot != 12) return "MODE " + std::to_string(custom);  // 12 is PX4
  const unsigned main = custom >> 16 & 0xFF, sub = custom >> 24;
  static const char* mains[] = {"", "MANUAL", "ALTITUDE", "POSITION", "AUTO", "ACRO",
                                "OFFBOARD", "STABILIZED", "RATTITUDE"};
  static const char* autos[] = {"", "READY", "TAKEOFF", "HOLD", "MISSION", "RETURN", "LAND",
                                "", "FOLLOW", "PRECISION LAND"};
  if (main == 4 && sub < std::size(autos) && *autos[sub]) return autos[sub];
  if (main && main < std::size(mains)) return mains[main];
  return "MODE " + std::to_string(main);
}
}  // namespace

void MavParser::feed(const uint8_t* data, size_t size,
                     const std::function<void(MavFrame&&)>& onFrame) {
  buffer_.insert(buffer_.end(), data, data + size);
  size_t at = 0;
  while (at < buffer_.size()) {
    const uint8_t* p = buffer_.data() + at;
    const size_t left = buffer_.size() - at;
    const bool v2 = p[0] == 0xFD;
    if (!v2 && p[0] != 0xFE) { ++at; continue; }
    const size_t header = v2 ? 10 : 6;
    if (left < header) break;
    const size_t length = p[1], body = header + length + 2;
    const size_t total = body + (v2 && (p[2] & 1) ? 13 : 0);  // 13-byte signature
    if (left < total) break;
    MavFrame f;
    f.sequence = p[v2 ? 4 : 2];
    f.system = p[v2 ? 5 : 3];
    f.component = p[v2 ? 6 : 4];
    f.message = v2 ? uint32_t(p[7] | p[8] << 8 | p[9] << 16) : p[5];
    if (const int extra = crcExtra(f.message); extra >= 0) {
      const uint16_t sent = uint16_t(p[body - 2] | p[body - 1] << 8);
      if (crc(p + 1, header - 1 + length, uint8_t(extra)) != sent) { ++at; continue; }
    }
    // Unknown messages cannot be checked, but they still count towards packet loss.
    std::memcpy(f.payload.data(), p + header, length);
    f.raw.assign(p, p + total);
    onFrame(std::move(f));
    at += total;
  }
  buffer_.erase(buffer_.begin(), buffer_.begin() + long(at));
}

// Puts autopilot timestamps on the receiver's clock. The smallest delay seen so far sets the
// offset, so network jitter does not turn into position error.
double MavDecoder::stamp(System& s, uint32_t bootMs, double receivedAt) {
  const double boot = bootMs / 1000.0, offset = receivedAt - boot;
  if (!s.haveClock || boot < s.lastBoot - 1 || std::abs(offset - s.clockOffset) > 5) {
    s.clockOffset = offset;
    s.haveClock = true;
  }
  s.lastBoot = boot;
  s.clockOffset = std::min(s.clockOffset, offset);
  return boot + s.clockOffset;
}

void MavDecoder::apply(const MavFrame& f, double t, Dataset& data) {
  if (f.component != 1) return;  // the autopilot
  const std::string name = "MAV " + std::to_string(f.system);
  // Only the messages below create a vehicle; an unverified frame must not.
  if (crcExtra(f.message) < 0 && !data.vehicles.count(name)) return;
  System& s = systems_[f.system];
  Vehicle& v = data.vehicles[name];
  v.commandsAreSampled = true;

  if (s.sequence >= 0) s.lost += uint8_t(f.sequence - s.sequence - 1);
  else s.lossSince = t;
  s.sequence = f.sequence;
  ++s.received;
  if (t - s.lossSince >= 1) {
    v.packetLoss.add(t, float(100.0 * double(s.lost) / double(s.lost + s.received)));
    s.lost = s.received = 0;
    s.lossSince = t;
  }

  switch (f.message) {
    case HEARTBEAT:
      v.status.add(t, {(get<uint8_t>(f, 6) & 128) != 0,
                       modeName(get<uint8_t>(f, 5), get<uint32_t>(f, 0))});
      break;
    case SYS_STATUS:
      if (const int remaining = get<int8_t>(f, 30); remaining >= 0)
        v.battery.add(t, float(remaining) / 100);
      break;
    case GPS_RAW_INT: {
      const int satellites = get<uint8_t>(f, 29);
      v.gps.add(t, {get<uint8_t>(f, 28), satellites == 255 ? 0 : satellites});
      break;
    }
    case ATTITUDE:
      v.attitude.add(stamp(s, get<uint32_t>(f, 0), t), {fromEuler(vec(f, 4)), vec(f, 16)});
      break;
    case ATTITUDE_QUATERNION:
      v.attitude.add(stamp(s, get<uint32_t>(f, 0), t), {quat(f, 4), vec(f, 20)});
      break;
    case LOCAL_POSITION_NED:
      if (const Vec3 p = vec(f, 4); p.finite()) {
        v.odometry.add(stamp(s, get<uint32_t>(f, 0), t), {p, vec(f, 16)});
        s.lastPosition = t;
      }
      break;
    case ATTITUDE_TARGET: {
      const int ignored = get<uint8_t>(f, 36);
      const Vec3 rates = ignored & 7 ? Vec3{NAN, NAN, NAN} : vec(f, 20);
      v.command.add(stamp(s, get<uint32_t>(f, 0), t),
                    {rates, ignored & 64 ? NAN : get<float>(f, 32)});
      break;
    }
    case POSITION_TARGET_LOCAL_NED: {
      const Vec3 p = vec(f, 4);
      const int frame = get<uint8_t>(f, 50);
      if (!(get<uint16_t>(f, 48) & 7) && p.finite() && frame == 1)
        v.reference.add(stamp(s, get<uint32_t>(f, 0), t), p);
      break;
    }
    case ESTIMATOR_STATUS: {
      // Attitude and velocity valid, some horizontal position, and no fault flags.
      const int flags = get<uint16_t>(f, 40);
      v.estimatorOk.add(t, (flags & 7) == 7 && (flags & 0x18) && !(flags & 0xC80));
      break;
    }
    case ODOMETRY: {
      // Same estimate as LOCAL_POSITION_NED, so only used when that is not being streamed.
      const Vec3 p = vec(f, 8);
      const int frame = get<uint8_t>(f, 228), child = get<uint8_t>(f, 229);
      if (t - s.lastPosition < 2 || frame != 1 || !p.finite()) break;
      const auto q = quat(f, 20);
      const bool body = child == 8 || child == 12;  // BODY_NED (old) or BODY_FRD
      v.odometry.add(t, {p, body ? rotate(q, vec(f, 36)) : vec(f, 36)});
      v.attitude.add(t, {q, vec(f, 48)});
      break;
    }
  }
}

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

std::shared_ptr<Dataset> loadTlog(const std::string& path, std::string& error) {
  std::ifstream in(path, std::ios::binary);
  if (!in) { error = "Could not open " + path; return {}; }
  const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(in), {}};
  std::vector<MavPacket> packets;
  size_t at = 0;
  while (at + 8 + 2 < bytes.size()) {
    uint64_t us = 0;
    for (int i = 0; i < 8; ++i) us = us << 8 | bytes[at + size_t(i)];
    const uint8_t* p = bytes.data() + at + 8;
    const size_t left = bytes.size() - at - 8;
    size_t total = 0;
    if (p[0] == 0xFD && left > 2) total = size_t(p[1]) + 12 + (p[2] & 1 ? 13 : 0);
    if (p[0] == 0xFE) total = size_t(p[1]) + 8;
    if (!total) { ++at; continue; }  // damaged: look for the next record
    if (total > left) break;         // cut off mid-record
    bool good = false;
    MavParser().feed(p, total, [&](MavFrame&& f) {
      good = true;
      packets.push_back({double(us) / 1e6, std::move(f)});
    });
    at += good ? 8 + total : 1;
  }
  // The checksum does not cover the log's own timestamps. Drop any far from the rest, because one
  // damaged value would stretch the flight over centuries.
  std::vector<double> times;
  for (const MavPacket& p : packets) times.push_back(p.t);
  const auto middle = times.begin() + long(times.size() / 2);
  std::nth_element(times.begin(), middle, times.end());
  auto data = std::make_shared<Dataset>();
  MavDecoder decoder;
  for (const MavPacket& p : packets)
    if (std::abs(p.t - *middle) < 86400) decoder.apply(p.frame, p.t, *data);
  if (data->flying().empty()) { error = "No vehicle telemetry in " + path; return {}; }
  return data;
}

}  // namespace fd
