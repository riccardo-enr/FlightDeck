#include "ulog.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>

namespace fd {

namespace {
using Bytes = std::vector<uint8_t>;
constexpr uint8_t kMagic[] = {'U', 'L', 'o', 'g', 0x01, 0x12, 0x35};
constexpr uint8_t kSync[] = {0x2F, 0x73, 0x13, 0x20, 0x25, 0x0C, 0xBB, 0x12};

struct Field { std::string type; size_t count = 1; };
struct Layout { std::vector<std::pair<std::string, Field>> fields; };

size_t baseSize(const std::string& type) {
  static const std::map<std::string, size_t> sizes{
      {"int8_t", 1}, {"uint8_t", 1}, {"bool", 1}, {"char", 1}, {"int16_t", 2}, {"uint16_t", 2},
      {"int32_t", 4}, {"uint32_t", 4}, {"float", 4}, {"int64_t", 8}, {"uint64_t", 8}, {"double", 8}};
  const auto it = sizes.find(type);
  return it == sizes.end() ? 0 : it->second;
}

template <class T>
T get(const uint8_t* p) {
  T value;
  std::memcpy(&value, p, sizeof value);
  return value;
}

// A located field, ready to read from any message of its topic.
struct Slot {
  std::string type;
  size_t offset = 0, count = 0;
  explicit operator bool() const { return count > 0; }
};

struct Message {
  const uint8_t* data = nullptr;
  size_t size = 0;
  double read(const Slot& s, size_t i = 0) const {
    const size_t width = baseSize(s.type), at = s.offset + i * width;
    if (i >= s.count || at + width > size) return kNaN;
    const uint8_t* p = data + at;
    if (s.type == "float") return get<float>(p);
    if (s.type == "double") return get<double>(p);
    if (s.type == "int8_t") return get<int8_t>(p);
    if (s.type == "int16_t") return get<int16_t>(p);
    if (s.type == "uint16_t") return get<uint16_t>(p);
    if (s.type == "int32_t") return get<int32_t>(p);
    if (s.type == "uint32_t") return get<uint32_t>(p);
    if (s.type == "int64_t") return double(get<int64_t>(p));
    if (s.type == "uint64_t") return double(get<uint64_t>(p));
    return *p;
  }
  Vec3 vec(const Slot& s) const { return {float(read(s, 0)), float(read(s, 1)), float(read(s, 2))}; }
};

struct Topic {
  std::vector<std::pair<double, Message>> messages;
  std::string format;
};

class Log {
 public:
  explicit Log(Bytes bytes) : bytes_(std::move(bytes)) {}

  std::string parse() {
    if (bytes_.size() < 16 || std::memcmp(bytes_.data(), kMagic, sizeof kMagic)) return "This is not a PX4 .ulg log";
    std::vector<size_t> starts{16};
    size_t at = 16;
    // The flag message comes first when present, and lists where crash data was appended.
    if (bytes_.size() >= at + 3 + 40 && bytes_[at + 2] == 'B') {
      const uint8_t* flags = bytes_.data() + at + 3;
      bool unknown = flags[8] & ~1;
      for (int i = 9; i < 16; ++i) unknown |= flags[i] != 0;
      if (unknown) return "This log uses a newer format than FlightDeck understands";
      if (flags[8] & 1)
        for (int i = 0; i < 3; ++i)
          if (const uint64_t offset = get<uint64_t>(flags + 16 + 8 * i); offset > starts.back() && offset < bytes_.size())
            starts.push_back(size_t(offset));
    }
    starts.push_back(bytes_.size());
    // The message before an appended section can be cut short, so sections are read separately.
    for (size_t i = 0; i + 1 < starts.size(); ++i) section(starts[i], starts[i + 1]);
    dropStrayTimes();
    return "";
  }

  const Topic* topic(const std::string& name) const {
    const auto it = topics_.find(name);
    return it == topics_.end() || it->second.messages.empty() ? nullptr : &it->second;
  }

  Slot slot(const Topic& topic, const std::string& name) const {
    const auto layout = layouts_.find(topic.format);
    if (layout == layouts_.end()) return {};
    size_t offset = 0;
    for (const auto& [field, f] : layout->second.fields) {
      if (field == name) return baseSize(f.type) ? Slot{f.type, offset, f.count} : Slot{};
      const size_t size = sizeOf(f.type, 0);
      if (!size) return {};
      offset += size * f.count;
    }
    return {};
  }

 private:
  void section(size_t at, size_t end) {
    while (at + 3 <= end) {
      const size_t size = get<uint16_t>(bytes_.data() + at);
      const uint8_t type = bytes_[at + 2];
      if (!std::strchr("BFIMPQALCDRSOT", type) || !type || !size) {
        // Damaged: carry on from the next sync message.
        const auto from = bytes_.begin() + long(at), to = bytes_.begin() + long(end);
        const auto sync = std::search(from + 1, to, std::begin(kSync), std::end(kSync));
        if (sync == to) return;
        at = size_t(sync - bytes_.begin()) + sizeof kSync;
        continue;
      }
      if (at + 3 + size > end) return;
      const uint8_t* p = bytes_.data() + at + 3;
      if (type == 'F') format({reinterpret_cast<const char*>(p), size});
      if (type == 'A' && size > 3)
        // Only the first instance of each topic, which is the one PX4 uses unless a sensor fails.
        subscriptions_[get<uint16_t>(p + 1)] =
            p[0] ? "" : std::string(reinterpret_cast<const char*>(p + 3), size - 3);
      if (type == 'D' && size > 10) data(get<uint16_t>(p), {p + 2, size - 2});
      at += 3 + size;
    }
  }

  // "name:type field;type[3] field;"
  void format(const std::string& text) {
    const size_t colon = text.find(':');
    if (colon == std::string::npos) return;
    Layout layout;
    for (size_t from = colon + 1; from < text.size();) {
      const size_t to = std::min(text.find(';', from), text.size());
      const std::string item = text.substr(from, to - from);
      from = to + 1;
      const size_t space = item.find(' ');
      if (space == std::string::npos) continue;
      Field f{item.substr(0, space)};
      if (const size_t bracket = f.type.find('['); bracket != std::string::npos) {
        f.count = size_t(std::clamp(std::atoi(f.type.c_str() + bracket + 1), 0, 65535));
        f.type.resize(bracket);
      }
      layout.fields.emplace_back(item.substr(space + 1), f);
    }
    layouts_[text.substr(0, colon)] = std::move(layout);
  }

  void data(uint16_t id, Message m) {
    const auto it = subscriptions_.find(id);
    if (it == subscriptions_.end() || it->second.empty()) return;
    Topic& t = topics_[it->second];
    t.format = it->second;
    // Every logged topic starts with its timestamp, but older formats can place it elsewhere.
    const double us = m.read(slot(t, "timestamp"));
    if (!std::isnan(us)) t.messages.emplace_back(us / 1e6, m);
  }

  // Nothing in a log is checksummed. One damaged time would otherwise stretch the whole flight.
  void dropStrayTimes() {
    std::vector<double> times;
    for (const auto& [name, t] : topics_)
      for (const auto& m : t.messages) times.push_back(m.first);
    if (times.empty()) return;
    const auto middle = times.begin() + long(times.size() / 2);
    std::nth_element(times.begin(), middle, times.end());
    for (auto& [name, t] : topics_)
      std::erase_if(t.messages, [&](const auto& m) { return std::abs(m.first - *middle) > 86400; });
  }

  size_t sizeOf(const std::string& type, int depth) const {
    if (const size_t size = baseSize(type)) return size;
    const auto it = layouts_.find(type);
    if (it == layouts_.end() || depth > 4) return 0;
    size_t total = 0;
    for (const auto& [name, f] : it->second.fields) {
      const size_t size = sizeOf(f.type, depth + 1);
      if (!size) return 0;
      total += size * f.count;
    }
    return total;
  }

  Bytes bytes_;
  std::map<std::string, Layout> layouts_;
  std::map<uint16_t, std::string> subscriptions_;
  std::map<std::string, Topic> topics_;
};

// Position setpoints. The names changed over the years.
bool addReference(const Log& log, const std::string& name, Vehicle& v) {
  const Topic* t = log.topic(name);
  if (!t) return false;
  const Slot position = log.slot(*t, "position"), x = log.slot(*t, "x"), y = log.slot(*t, "y"), z = log.slot(*t, "z");
  for (const auto& [time, m] : t->messages) {
    const Vec3 p = position ? m.vec(position) : Vec3{float(m.read(x)), float(m.read(y)), float(m.read(z))};
    if (p.finite()) v.reference.add(time, p);
  }
  return !v.reference.empty();
}

void addAttitude(const Log& log, Vehicle& v) {
  const Topic* attitude = log.topic("vehicle_attitude");
  if (!attitude) return;
  const Slot q = log.slot(*attitude, "q"), roll = log.slot(*attitude, "rollspeed"),
             pitch = log.slot(*attitude, "pitchspeed"), yaw = log.slot(*attitude, "yawspeed");
  static const Topic none;
  const Topic* velocity = log.topic("vehicle_angular_velocity");
  if (!velocity) velocity = &none;
  const Slot xyz = log.slot(*velocity, "xyz");
  // Two topics at different rates: emit at each distinct time, holding the other one's latest value.
  Attitude now;
  now.rates = {NAN, NAN, NAN};
  bool known = false;
  size_t a = 0, w = 0;
  while (a < attitude->messages.size() || w < velocity->messages.size()) {
    const bool first = w == velocity->messages.size() ||
                       (a < attitude->messages.size() && attitude->messages[a].first <= velocity->messages[w].first);
    const auto& [time, m] = first ? attitude->messages[a++] : velocity->messages[w++];
    if (first) {
      for (size_t i = 0; i < 4; ++i) now.q[i] = float(m.read(q, i));
      known = std::isfinite(now.q[0] + now.q[1] + now.q[2] + now.q[3]);
      if (roll) now.rates = {float(m.read(roll)), float(m.read(pitch)), float(m.read(yaw))};
    } else {
      now.rates = m.vec(xyz);
    }
    // Both often carry the same timestamp, so wait until every message for this time is in.
    const auto pending = [time = time](const Topic& t, size_t i) { return i < t.messages.size() && t.messages[i].first == time; };
    if (known && !pending(*attitude, a) && !pending(*velocity, w)) v.attitude.add(time, now);
  }
}
}  // namespace

Vec3 Lemniscate::at(double t) const {
  return {float(amplitude * std::sin(omega * t)), float(amplitude / 2 * std::sin(2 * omega * t)), float(-height)};
}

bool addLemniscate(Vehicle& v, const Lemniscate& shape) {
  const auto offboard = std::find_if(v.status.v.begin(), v.status.v.end(),
                                     [](const Status& s) { return s.armed && s.mode == "OFFBOARD"; });
  if (offboard == v.status.v.end()) return false;
  const size_t first = size_t(offboard - v.status.v.begin());
  double end = v.end();
  for (size_t i = first; i < v.status.size(); ++i)
    if (!v.status.v[i].armed || v.status.v[i].mode != "OFFBOARD") { end = v.status.t[i]; break; }
  for (size_t i = v.odometry.lower(v.status.t[first]); i < v.odometry.size() && v.odometry.t[i] < end; ++i) {
    const double height = -v.odometry.v[i].position.z;
    if (height < shape.startHeight) continue;
    double start = v.odometry.t[i];
    if (i) {  // logs hold only a few positions a second, so find the crossing between two of them
      const double before = -v.odometry.v[i - 1].position.z;
      if (before < shape.startHeight && start - v.odometry.t[i - 1] < 1)
        start -= (start - v.odometry.t[i - 1]) * (height - shape.startHeight) / (height - before);
    }
    v.reference = {};
    for (long k = 0; start + double(k) / 50 <= end; ++k)
      v.reference.add(start + double(k) / 50, shape.at(double(k) / 50));
    return true;
  }
  return false;
}

std::shared_ptr<Dataset> loadUlog(const std::string& path, std::string& error) {
  std::ifstream in(path, std::ios::binary);
  if (!in) { error = "Could not open " + path; return {}; }
  Log log(Bytes{std::istreambuf_iterator<char>(in), {}});
  if (error = log.parse(); !error.empty()) return {};

  auto dataset = std::make_shared<Dataset>();
  Vehicle v;
  v.commandsAreSampled = true;  // the logger keeps only some of the setpoints
  const auto each = [&](const char* name, auto prepare) {
    if (const Topic* t = log.topic(name)) {
      const auto use = prepare([&](const char* field) { return log.slot(*t, field); });
      for (const auto& [time, m] : t->messages) use(time, m);
    }
  };
  addAttitude(log, v);
  each("vehicle_local_position", [&](auto slot) {
    return [&v, x = slot("x"), y = slot("y"), z = slot("z"), vx = slot("vx"), vy = slot("vy"), vz = slot("vz"),
            xyValid = slot("xy_valid"), zValid = slot("z_valid")](double t, const Message& m) {
      const Vec3 p{float(m.read(x)), float(m.read(y)), float(m.read(z))};
      if (!p.finite() || m.read(xyValid) == 0 || m.read(zValid) == 0) return;
      v.odometry.add(t, {p, {float(m.read(vx)), float(m.read(vy)), float(m.read(vz))}});
    };
  });
  if (!addReference(log, "trajectory_setpoint", v)) addReference(log, "vehicle_local_position_setpoint", v);
  each("vehicle_rates_setpoint", [&](auto slot) {
    return [&v, roll = slot("roll"), pitch = slot("pitch"), yaw = slot("yaw"), body = slot("thrust_body"),
            thrust = slot("thrust")](double t, const Message& m) {
      v.command.add(t, {{float(m.read(roll)), float(m.read(pitch)), float(m.read(yaw))},
                        float(body ? -m.read(body, 2) : m.read(thrust))});
    };
  });
  each("vehicle_status", [&](auto slot) {
    return [&v, arming = slot("arming_state"), nav = slot("nav_state")](double t, const Message& m) {
      if (const double state = m.read(nav); !std::isnan(state))
        v.status.add(t, {m.read(arming) == 2, px4ModeName(int(state))});
    };
  });
  each("battery_status", [&](auto slot) {
    return [&v, remaining = slot("remaining"), connected = slot("connected")](double t, const Message& m) {
      if (const double r = m.read(remaining); r >= 0 && m.read(connected) != 0) v.battery.add(t, float(r));
    };
  });
  for (const char* name : {"vehicle_gps_position", "vehicle_gnss"})
    each(name, [&](auto slot) {
      return [&v, fix = slot("fix_type"), used = slot("satellites_used")](double t, const Message& m) {
        if (const double f = m.read(fix); !std::isnan(f)) v.gps.add(t, {int(f), int(std::max(0.0, m.read(used)))});
      };
    });
  each("estimator_status_flags", [&](auto slot) {
    std::vector<Slot> good, bad;
    for (const char* f : {"cs_tilt_align", "cs_yaw_align"}) good.push_back(slot(f));
    for (const char* f : {"cs_inertial_dead_reckoning", "fs_bad_acc_vertical", "fs_bad_acc_clipping", "reject_hor_vel",
                          "reject_ver_vel", "reject_hor_pos", "reject_ver_pos", "reject_yaw"})
      bad.push_back(slot(f));
    return [&v, good, bad](double t, const Message& m) {
      const bool ok = std::all_of(good.begin(), good.end(), [&](const Slot& s) { return m.read(s) == 1; }) &&
                      std::none_of(bad.begin(), bad.end(), [&](const Slot& s) { return m.read(s) == 1; });
      v.estimatorOk.add(t, ok);
    };
  });
  if (!v.flying()) { error = "No position or attitude in " + path; return {}; }
  dataset->vehicles[""] = std::move(v);
  return dataset;
}

}  // namespace fd
