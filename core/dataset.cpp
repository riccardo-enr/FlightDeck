#include "dataset.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>

namespace fd {

namespace {
constexpr double kReferenceGap = 0.5;
const std::array<SignalInfo, kSignalCount> kSignals{{
    {"Tracking error", "cm", "tracking_error_cm"},
    {"HOSM force north", "N", "force_north_n"},
    {"HOSM force east", "N", "force_east_n"},
    {"HOSM force down", "N", "force_down_n"},
    {"Thrust command", "%", "thrust_pct"},
    {"Roll rate", "°/s", "roll_rate_dps"},
    {"Pitch rate", "°/s", "pitch_rate_dps"},
    {"Yaw rate", "°/s", "yaw_rate_dps"},
    {"Solver time", "ms", "solver_ms"},
    {"Controller frequency", "Hz", "controller_hz"},
    {"Planner frequency", "Hz", "planner_hz"},
}};

double axis(Vec3 v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
int rateAxis(Signal s) { return int(s) - int(Signal::RollRate); }
// Arrivals per second over the trailing second.
double arrivalRate(const std::vector<double>& times, double t) {
  const auto first = std::upper_bound(times.begin(), times.end(), t - 1.0);
  const auto last = std::upper_bound(first, times.end(), t);
  const auto n = last - first;
  if (times.empty() || times.front() > t - 0.3) return kNaN;  // too few to judge yet
  if (n < 2) return 0;
  const double span = *(last - 1) - *first, period = span / double(n - 1);
  if (period <= 0) return 0;
  // A stalled sender must read low even while old messages are still inside the window.
  return double(n - 1) / (t - *(last - 1) > 2 * period ? t - *first : span);
}

bool isRate(Signal s) { return s >= Signal::RollRate && s <= Signal::YawRate; }

template <class T, class F>
Curve collect(const Series<T>& s, double from, double to, F f) {
  Curve c;
  for (size_t i = s.lower(from), n = s.upper(to); i < n; ++i) {
    c.t.push_back(s.t[i]);
    c.v.push_back(f(s.t[i], s.v[i]));
  }
  return c;
}
}  // namespace

bool readFile(const std::string& path, std::vector<uint8_t>& bytes) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::error_code unknown;
  if (const auto size = std::filesystem::file_size(path, unknown); !unknown) bytes.reserve(size + (1 << 20));
  constexpr size_t kBlock = 1 << 20;  // in blocks, because a device or pipe has no size to ask for
  while (in) {
    const size_t used = bytes.size();
    bytes.resize(used + kBlock);
    in.read(reinterpret_cast<char*>(bytes.data() + used), kBlock);
    bytes.resize(used + size_t(in.gcount()));
  }
  return true;
}

double now() {
  using namespace std::chrono;
  static const double start = duration<double>(system_clock::now().time_since_epoch()).count();
  static const auto begin = steady_clock::now();
  return start + duration<double>(steady_clock::now() - begin).count();
}

const SignalInfo& info(Signal s) { return kSignals.at(size_t(s)); }

Euler toEuler(const std::array<float, 4>& q) {
  const double w = q[0], x = q[1], y = q[2], z = q[3];
  return {std::atan2(2 * (w * x + y * z), 1 - 2 * (x * x + y * y)) * kRadToDeg,
          std::asin(std::clamp(2 * (w * y - z * x), -1.0, 1.0)) * kRadToDeg,
          std::atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z)) * kRadToDeg};
}

std::string px4ModeName(int state) {
  switch (state) {
    case 0: return "MANUAL"; case 1: return "ALTITUDE"; case 2: return "POSITION";
    case 3: return "MISSION"; case 4: return "HOLD"; case 5: return "RETURN";
    case 6: return "POSITION SLOW"; case 10: return "ACRO"; case 12: return "DESCEND";
    case 13: return "TERMINATION"; case 14: return "OFFBOARD"; case 15: return "STABILIZED";
    case 17: return "TAKEOFF"; case 18: return "LAND"; case 19: return "FOLLOW";
    case 20: return "PRECISION LAND"; case 21: return "ORBIT";
    default: return state >= 23 && state <= 30 ? "EXTERNAL " + std::to_string(state - 22)
                                               : "MODE " + std::to_string(state);
  }
}

std::optional<Vec3> Vehicle::referenceAt(double t) const {
  size_t next = reference.upper(t);
  return referenceAt(t, next);
}

std::optional<Vec3> Vehicle::referenceAt(double t, size_t& next) const {
  // Steps cover the usual case. After a long jump, search.
  for (int steps = 0; next < reference.size() && reference.t[next] <= t; ++next)
    if (++steps > 16) { next = reference.upper(t); break; }
  const size_t i = next;
  if (i == 0 || t - reference.t[i - 1] > kReferenceGap) return {};
  const Vec3 a = reference.v[i - 1];
  if (i == reference.size()) return a;
  const double gap = reference.t[i] - reference.t[i - 1];
  if (gap > kReferenceGap) return a;
  return a + (reference.v[i] - a) * float((t - reference.t[i - 1]) / gap);
}

double Vehicle::frequencyAt(double t) const {
  if (commandsAreSampled) return kNaN;
  return arrivalRate(command.empty() ? accelerationCommand.t : command.t, t);
}

bool Vehicle::has(Signal s) const {
  if (s == Signal::TrackingError) return !reference.empty() && !odometry.empty();
  if (isRate(s)) return !attitude.empty();
  if (s == Signal::Thrust) return !command.empty();
  if (s == Signal::SolverTime) return !solverMs.empty();
  if (s == Signal::Frequency) return !commandsAreSampled && !(command.empty() && accelerationCommand.empty());
  if (s == Signal::PlannerFrequency) return !plan.empty();
  return !force.empty();
}

double Vehicle::value(Signal s, double t) const {
  if (s == Signal::TrackingError) {
    const auto* o = odometry.at(t);
    const auto r = referenceAt(t);
    return o && r ? (o->position - *r).norm() * 100 : kNaN;
  }
  if (isRate(s)) {
    const auto* o = attitude.at(t);
    return o ? axis(o->rates, rateAxis(s)) * kRadToDeg : kNaN;
  }
  if (s == Signal::Thrust) {
    const auto* c = command.at(t);
    return c ? c->thrust * 100 : kNaN;
  }
  if (s == Signal::SolverTime) {
    const auto* m = solverMs.at(t);
    return m ? *m : kNaN;
  }
  if (s == Signal::Frequency) return frequencyAt(t);
  if (s == Signal::PlannerFrequency) return arrivalRate(plan.t, t);
  const auto* f = force.at(t);
  return f ? axis(*f, int(s) - int(Signal::ForceX)) : kNaN;
}

Curve Vehicle::curve(Signal s, double from, double to) const {
  if (s == Signal::TrackingError)
    return collect(odometry, from, to, [this, next = reference.upper(from)](double t, const Odometry& o) mutable {
      const auto r = referenceAt(t, next);
      return r ? (o.position - *r).norm() * 100 : kNaN;
    });
  if (isRate(s))
    return collect(attitude, from, to, [s](double, const Attitude& o) {
      return axis(o.rates, rateAxis(s)) * kRadToDeg;
    });
  if (s == Signal::Thrust)
    return collect(command, from, to, [](double, const Command& c) { return c.thrust * 100.0; });
  if (s == Signal::SolverTime)
    return collect(solverMs, from, to, [](double, float ms) { return double(ms); });
  if (s == Signal::Frequency || s == Signal::PlannerFrequency) {
    Curve c;
    if (!flying() || !has(s)) return c;
    const double lo = std::max(from, start()), hi = std::min(to, end());
    for (long k = long(std::ceil(lo * 10)); k <= long(std::floor(hi * 10)); ++k) {
      c.t.push_back(double(k) / 10);
      c.v.push_back(value(s, double(k) / 10));
    }
    return c;
  }
  const int i = int(s) - int(Signal::ForceX);
  return collect(force, from, to, [i](double, Vec3 f) { return axis(f, i); });
}

Curve Vehicle::setpointCurve(Signal s, double from, double to) const {
  if (const int i = int(s) - int(Signal::ForceX); i >= 0 && i < 3)
    return collect(trueForce, from, to, [i](double, Vec3 f) { return axis(f, i); });
  if (!isRate(s)) return {};
  return collect(command, from, to, [s](double, const Command& c) {
    return axis(c.rates, rateAxis(s)) * kRadToDeg;
  });
}

void Vehicle::trim(double before) {
  odometry.trim(before); attitude.trim(before); reference.trim(before); referencePath.trim(before);
  prediction.trim(before); samples.trim(before); covariance.trim(before); force.trim(before);
  trueForce.trim(before); wind.trim(before); command.trim(before);
  accelerationCommand.trim(before); plan.trim(before); solverMs.trim(before); battery.trim(before);
  status.trim(before); gps.trim(before); estimatorOk.trim(before); roundTripMs.trim(before);
  packetLoss.trim(before);
}

double Vehicle::start() const {
  if (odometry.empty() || attitude.empty()) return odometry.empty() ? attitude.t.front() : odometry.t.front();
  return std::min(odometry.t.front(), attitude.t.front());
}

double Vehicle::end() const {
  if (odometry.empty() || attitude.empty()) return odometry.empty() ? attitude.t.back() : odometry.t.back();
  return std::max(odometry.t.back(), attitude.t.back());
}

std::vector<std::string> Dataset::flying() const {
  std::vector<std::string> names;
  for (const auto& [name, v] : vehicles)
    if (v.flying()) names.push_back(name);
  return names;
}

double Dataset::start() const {
  double t = std::numeric_limits<double>::infinity();
  for (const auto& [name, v] : vehicles)
    if (v.flying()) t = std::min(t, v.start());
  return std::isfinite(t) ? t : 0;
}

double Dataset::end() const {
  double t = 0;
  for (const auto& [name, v] : vehicles)
    if (v.flying()) t = std::max(t, v.end());
  return t;
}

void Dataset::trim(double before) {
  for (auto& [name, v] : vehicles) v.trim(before);
  map.trim(before);
  coverage.trim(before);
  // Obstacles and waypoints are usually latched, so they stay valid however old they are.
}

}  // namespace fd
