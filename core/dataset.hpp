// In-memory telemetry for one run. No Qt or ROS types in here.
//
// World coordinates are NED metres, as PX4 publishes them. Times are seconds, as received.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fd {

// Reads a whole file. False if it cannot be opened.
bool readFile(const std::string& path, std::vector<uint8_t>& bytes);

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kRadToDeg = 57.29577951308232;

// Unix time in seconds that never jumps: the system clock is read once, so a later time sync cannot
// make live samples arrive out of order.
double now();

struct Vec3 {
  float x = 0, y = 0, z = 0;
  Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
  Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
  Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
  double norm() const { return std::sqrt(double(x) * x + double(y) * y + double(z) * z); }
  bool finite() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }
};
using Line = std::vector<Vec3>;

struct Odometry { Vec3 position, velocity; };  // NED
struct Attitude {
  std::array<float, 4> q{1, 0, 0, 0};  // w x y z, body FRD to NED
  Vec3 rates;                          // body FRD, rad/s
};
struct Euler { double roll, pitch, yaw; };  // degrees
Euler toEuler(const std::array<float, 4>& q);

struct Command { Vec3 rates; float thrust = 0; };  // rad/s, normalised 0..1
struct Status { bool armed = false; std::string mode; };
std::string px4ModeName(int navState);
struct Gps { int fix = 0, satellites = 0; };  // satellites is -1 when unknown

struct Obstacle {
  enum Shape { Box, Sphere, Cylinder } shape = Box;
  Vec3 position, size;
  float yawDeg = 0;  // NED: clockwise seen from above
};

// Samples ordered by time. Out-of-order samples are dropped.
template <class T>
struct Series {
  std::vector<double> t;
  std::vector<T> v;

  bool add(double time, T value, double minGap = 0) {
    if (!t.empty() && (time < t.back() || time - t.back() < minGap)) return false;
    t.push_back(time);
    v.push_back(std::move(value));
    return true;
  }
  bool empty() const { return t.empty(); }
  size_t size() const { return t.size(); }
  // First index with time >= `time`.
  size_t lower(double time) const {
    return size_t(std::lower_bound(t.begin(), t.end(), time) - t.begin());
  }
  // First index with time > `time`.
  size_t upper(double time) const {
    return size_t(std::upper_bound(t.begin(), t.end(), time) - t.begin());
  }
  // Latest value at or before `time`, unless it is older than maxAge.
  const T* at(double time, double maxAge = 1.0) const {
    const size_t i = upper(time);
    return i && time - t[i - 1] <= maxAge ? &v[i - 1] : nullptr;
  }
  void trim(double before) {
    const size_t n = lower(before);
    if (n < 256 && n * 4 < t.size()) return;  // erase in batches, not once per message
    t.erase(t.begin(), t.begin() + long(n));
    v.erase(v.begin(), v.begin() + long(n));
  }
};

enum class Signal {
  TrackingError, ForceX, ForceY, ForceZ, Thrust, RollRate, PitchRate, YawRate, SolverTime, Frequency,
  PlannerFrequency
};
constexpr int kSignalCount = 11;
struct SignalInfo { const char* name; const char* unit; const char* column; };
const SignalInfo& info(Signal s);

struct Curve { std::vector<double> t, v; };

// Predicted position spread at one step of the horizon. The axes are half as long as the marker.
struct Ellipsoid {
  Vec3 centre;               // m, NED
  std::array<Vec3, 3> axes;  // m, NED
  bool steered = false;      // with the covariance-steering feedback, or without it
};

struct Vehicle {
  Series<Odometry> odometry;
  Series<Attitude> attitude;
  Series<Vec3> reference;
  Series<Line> referencePath;         // reference preview over the controller horizon
  Series<Line> prediction;
  Series<std::vector<Line>> samples;
  Series<std::vector<Ellipsoid>> covariance;
  Series<Vec3> force;                 // N, NED
  Series<Vec3> wind;                  // true wind velocity from a simulator, m/s, NED
  Series<Vec3> trueForce;             // the real one from a simulator, to check the estimate, N, NED
  Series<Command> command;            // body-rate setpoints
  bool commandsAreSampled = false;    // MAVLink streams setpoints at its own rate
  Series<char> accelerationCommand;   // arrival times, for controllers that command acceleration
  Series<char> plan;                  // arrival times of a planner's plans
  Series<float> solverMs;
  Series<float> battery;              // 0..1
  Series<Status> status;
  Series<Gps> gps;
  Series<char> estimatorOk;
  Series<float> roundTripMs;
  Series<float> packetLoss;           // percent, MAVLink only

  // Interpolated reference. Empty where no reference is within half a second.
  std::optional<Vec3> referenceAt(double t) const;
  // The same, but quick for many times in increasing order. Start `next` at 0.
  std::optional<Vec3> referenceAt(double t, size_t& next) const;
  // Command rate over the trailing second, Hz.
  double frequencyAt(double t) const;
  bool has(Signal s) const;                // whether this vehicle ever reported it
  double value(Signal s, double t) const;  // NaN when there is no recent data
  Curve curve(Signal s, double from, double to) const;
  Curve setpointCurve(Signal s, double from, double to) const;  // body rates, and the true force for the HOSM force
  void trim(double before);
  bool flying() const { return !odometry.empty() || !attitude.empty(); }
  double start() const;
  double end() const;
};

// Occupied cells of the map an explorer has built so far, NED.
struct MapCells {
  Line cells;
  float size = 0.1f;  // m
};

struct Dataset {
  std::map<std::string, Vehicle> vehicles;  // by ROS namespace, or "MAV 1" for MAVLink system 1
  Series<std::vector<Obstacle>> obstacles;
  Series<Line> waypoints;
  Series<MapCells> map;
  Series<float> coverage;                        // explored volume, percent
  std::map<std::string, Obstacle> obstacleById;  // decoder state for incremental markers

  std::vector<std::string> flying() const;  // vehicles with position or attitude
  double start() const;                     // 0 when empty
  double end() const;
  void trim(double before);
};

// What came out of opening a recording: a run and any warnings, or no run and one error.
struct Opened {
  std::shared_ptr<Dataset> run;
  std::vector<std::string> warnings;
  std::string error;
};
constexpr const char* kCutShort = "This recording ends in the middle of a message, so the flight may have gone on for longer";
constexpr const char* kDamaged = "Parts of this recording are damaged and were skipped";
constexpr std::string_view kMcapMagic{"\x89MCAP0\r\n", 8};  // at both ends of a complete file

}  // namespace fd
