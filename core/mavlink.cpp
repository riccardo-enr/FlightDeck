#include "mavlink.hpp"

#include <cstring>
#include <iterator>

namespace fd {

namespace {
enum Id : uint32_t {
  HEARTBEAT = 0, SYS_STATUS = 1, GPS_RAW_INT = 24, ATTITUDE = 30, ATTITUDE_QUATERNION = 31,
  LOCAL_POSITION_NED = 32, GLOBAL_POSITION_INT = 33, ATTITUDE_TARGET = 83, POSITION_TARGET_LOCAL_NED = 85,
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
    case GLOBAL_POSITION_INT: return 104;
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

// Metres north and east of an origin. Good for the size of a test field.
Vec3 fromGlobal(double lat, double lon, double originLat, double originLon) {
  constexpr double kMetresPerDegree = 6371000 / kRadToDeg;
  const double dLon = std::remainder(lon - originLon, 360);  // may cross the antimeridian
  return {float((lat - originLat) * kMetresPerDegree),
          float(dLon * kMetresPerDegree * std::cos(originLat / kRadToDeg)), 0};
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
      if (get<uint8_t>(f, 5) == 8 || get<uint8_t>(f, 4) == 6) break;  // not an autopilot
      v.status.add(t, {(get<uint8_t>(f, 6) & 128) != 0,
                       modeName(get<uint8_t>(f, 5), get<uint32_t>(f, 0))});
      break;
    case SYS_STATUS:
      if (const int remaining = get<int8_t>(f, 30); remaining >= 0 && remaining <= 100)
        v.battery.add(t, float(remaining) / 100);
      break;
    case GPS_RAW_INT: {
      const int satellites = get<uint8_t>(f, 29);
      v.gps.add(t, {get<uint8_t>(f, 28), satellites == 255 ? -1 : satellites});
      break;
    }
    case ATTITUDE:
      if (vec(f, 4).finite())
        v.attitude.add(stamp(s, get<uint32_t>(f, 0), t), {fromEuler(vec(f, 4)), vec(f, 16)});
      break;
    case ATTITUDE_QUATERNION:
      v.attitude.add(stamp(s, get<uint32_t>(f, 0), t), {quat(f, 4), vec(f, 20)});
      break;
    case LOCAL_POSITION_NED:
      if (const Vec3 p = vec(f, 4); p.finite()) {
        if (!s.haveLocal && s.haveOrigin) v.odometry = {};  // had another origin
        s.haveLocal = true;
        v.odometry.add(stamp(s, get<uint32_t>(f, 0), t), {p, vec(f, 16)});
        s.lastPosition = t;
      }
      break;
    case GLOBAL_POSITION_INT: {
      // Only for vehicles that send no local position. The first fix is the origin.
      const double lat = get<int32_t>(f, 4) / 1e7, lon = get<int32_t>(f, 8) / 1e7;
      if (s.haveLocal || std::abs(lat) > 90 || std::abs(lon) > 180) break;
      if (!s.haveOrigin) s.originLat = lat, s.originLon = lon, s.haveOrigin = true;
      Vec3 p = fromGlobal(lat, lon, s.originLat, s.originLon);
      p.z = float(-get<int32_t>(f, 16) / 1000.0);  // above home
      const auto speed = [&](size_t offset) { return float(get<int16_t>(f, offset)) / 100; };
      v.odometry.add(stamp(s, get<uint32_t>(f, 0), t), {p, {speed(20), speed(22), speed(24)}});
      break;
    }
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
      if (t - s.lastPosition < 2 || s.haveOrigin || frame != 1 || !p.finite()) break;
      const auto q = quat(f, 20);
      const bool body = child == 8 || child == 12;  // BODY_NED (old) or BODY_FRD
      v.odometry.add(t, {p, body ? rotate(q, vec(f, 36)) : vec(f, 36)});
      v.attitude.add(t, {q, vec(f, 48)});
      break;
    }
  }
}

Opened loadTlog(const std::string& path) {
  std::vector<uint8_t> bytes;
  if (!readFile(path, bytes)) return {{}, {}, "Could not open this file"};
  struct Packet { double t; size_t at, size; };
  std::vector<Packet> packets;  // where they are, because decoded frames need far more memory
  bool checked = false, damaged = false;
  size_t at = 0;
  while (at + 8 + 2 < bytes.size()) {
    uint64_t us = 0;
    for (int i = 0; i < 8; ++i) us = us << 8 | bytes[at + size_t(i)];
    const uint8_t* p = bytes.data() + at + 8;
    const size_t left = bytes.size() - at - 8;
    size_t total = 0;
    if (p[0] == 0xFD && left > 2) total = size_t(p[1]) + 12 + (p[2] & 1 ? 13 : 0);
    if (p[0] == 0xFE) total = size_t(p[1]) + 8;
    if (!total) { ++at, damaged = true; continue; }  // look for the next record
    if (total > left) break;         // cut off mid-record
    bool good = false;
    MavParser().feed(p, total, [&](MavFrame&& f) {
      good = true;
      checked |= crcExtra(f.message) >= 0;
      packets.push_back({double(us) / 1e6, at + 8, total});
    });
    at += good ? 8 + total : 1;
    damaged |= !good;
  }
  if (!checked) return {};
  // The checksum does not cover the log's own timestamps. Drop any far from the rest, because one
  // damaged value would stretch the flight over centuries.
  std::vector<double> times;
  for (const Packet& p : packets) times.push_back(p.t);
  const auto middle = times.begin() + long(times.size() / 2);
  std::nth_element(times.begin(), middle, times.end());
  auto data = std::make_shared<Dataset>();
  MavDecoder decoder;
  for (const Packet& p : packets)
    if (std::abs(p.t - *middle) < 86400)
      MavParser().feed(bytes.data() + p.at, p.size, [&](MavFrame&& f) { decoder.apply(f, p.t, *data); });
    else
      damaged = true;
  if (data->flying().empty()) return {{}, {}, "No vehicle telemetry in this recording"};
  Opened o{data, {}, ""};
  if (at < bytes.size()) o.warnings.push_back(kCutShort);
  if (damaged) o.warnings.push_back(kDamaged);
  return o;
}

}  // namespace fd
