#include <unistd.h>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "analysis.hpp"
#include "check.hpp"
#include "comparison.hpp"
#include "demo.hpp"
#include "flightdeck.h"
#include "mavlink.hpp"
#include "recording.hpp"
#include "project.hpp"
#include "topics.hpp"

using namespace fd;

namespace {
void errorsAndFrequency() {
  Vehicle v;
  for (int i = 0; i <= 500; ++i) {
    const double t = 1000 + i * 0.01;
    v.reference.add(t, {float(i) * 0.01f, 0, -2});
    v.odometry.add(t + 0.005, {{float(i) * 0.01f + 0.005f, 0.03f, -2.04f}, {}});  // off by 5 cm
    if (i < 300) v.command.add(t, {});
  }
  const Stats s = segmentStats(v, 1000, 1004.9);
  CHECK(near(s.rmse, 5, 0.01) && near(s.rmseXY, 3, 0.01) && near(s.rmseZ, 4, 0.01));
  CHECK(near(s.peak, 5, 0.02));
  CHECK(near(v.frequencyAt(1002.5), 100, 0.5));
  CHECK(std::isnan(v.frequencyAt(1000.1)));  // too early to tell
  CHECK(v.frequencyAt(1003.5) < 60);  // commands stop at 1003: the rate falls at once
  CHECK(v.frequencyAt(1004.5) == 0);
  CHECK(std::isnan(v.value(Signal::SolverTime, 1002)));
  CHECK(!v.referenceAt(1006.0));  // a stale reference is not held forever
  CHECK(!v.has(Signal::PlannerFrequency) && v.curve(Signal::PlannerFrequency, 1000, 1005).t.empty());
  for (int i = 0; i < 30; ++i) v.plan.add(1000 + i * 0.1, 1);
  CHECK(near(v.value(Signal::PlannerFrequency, 1002.5), 10, 0.1));
  CHECK(v.value(Signal::PlannerFrequency, 1004.5) == 0);  // no plans after 1003
  CHECK(!v.curve(Signal::PlannerFrequency, 1001, 1002).t.empty());
  v.commandsAreSampled = true;
  CHECK(std::isnan(v.frequencyAt(1002.5)) && v.curve(Signal::Frequency, 1000, 1005).t.empty());
}

void events() {
  Dataset d;
  for (long i = 0; i < 6000; ++i)
    if (i < 3500 || i > 3800) addDemoTick(d, "", {}, 0, i);  // three seconds missing
  Vehicle& v = d.vehicles[""];
  v.status.add(60, {false, "LAND"});
  int peaks = 0, solves = 0, gaps = 0;
  double solve = 0;
  for (const Event& e : findEvents(v)) {
    if (e.kind == Event::SlowSolve) ++solves, solve = e.t;
    if (e.kind == Event::ErrorPeak) {
      ++peaks;
      CHECK(e.t > solve && e.t < solve + 2);  // the overshoot follows
    }
    if (e.kind == Event::Gap) {
      ++gaps;
      CHECK(near(e.t, 34.99, 0.02));
    }
  }
  CHECK(peaks == 3 && solves == 3 && gaps == 1);
  CHECK(findEvents(v).back().label == "LAND");
  CHECK(findEvents(Vehicle{}).empty());
}

void attitude() {
  const float h = std::sqrt(0.5f);
  CHECK(near(toEuler({h, h, 0, 0}).roll, 90, 0.01));
  CHECK(near(toEuler({h, 0, 0, h}).yaw, 90, 0.01));
}

void matching() {
  Dataset a, b;
  DemoVehicle vehicle, late;
  late.phase = -7.3;  // the same reference, flown 7.3 s later into the run
  late.errorScale = 2;
  for (long i = 0; i < 4000; ++i) {
    addDemoTick(a, "", vehicle, 1000, i);
    addDemoTick(b, "", late, 5000, i);
  }
  const auto r = matchSegment(a.vehicles[""], 1010, 1020, b.vehicles[""]);
  CHECK(r.match);
  CHECK(near(r.match->offset, 4007.3, 0.02) && r.match->residual < 0.02);
  // Too long for run B, and a reference run B never flew.
  CHECK(!matchSegment(a.vehicles[""], 1000, 1039.9, Vehicle{}).match);
  Vehicle elsewhere;
  for (int i = 0; i < 4000; ++i) elsewhere.reference.add(i * 0.01, {50, 50, -2});
  CHECK(!matchSegment(a.vehicles[""], 1010, 1020, elsewhere).match);
}

double measure(const Comparison& c, const std::string& key, bool ofA) {
  for (const Measure& m : c.measures)
    if (m.key == key) return ofA ? m.a : m.b;
  return kNaN;
}

// Flies along a curved reference from 10 s to `end`, `error` metres beside it. Airborne from 0 s.
Vehicle tracker(double end, float error, double shift = 0) {
  Vehicle v;
  for (int i = 0; i * 0.02 <= end; ++i) {
    const double t = i * 0.02, s = std::max(0.0, t - 10);
    const Vec3 r{float(s * s * 0.1), float(s), -2};
    if (t >= 10) v.reference.add(t + shift, r);
    v.odometry.add(t + shift, {r + Vec3{0, 0, error}, {}});
  }
  return v;
}

void comparing() {
  const Vehicle a = tracker(30, 0.1f), b = tracker(30, 0.2f, 100);
  const auto whole = compareTracking(a, {12, 20, true}, b);
  CHECK(whole.error.empty() && near(whole.startA, 12, 1e-9) && near(whole.startB, 112, 0.01) && near(whole.duration, 8, 1e-9));
  CHECK(near(measure(whole, "rmse_cm", true), 10, 0.1) && near(measure(whole, "rmse_cm", false), 20, 0.1));
  CHECK(whole.errorA.t.front() >= 0 && whole.errorA.t.back() <= 8 && near(whole.errorB.v.back(), 20, 0.1));

  // A selection is trimmed to the reference at both ends. Any other part moves to where it begins.
  const auto trimmed = compareTracking(a, {4, 16, true}, b);
  CHECK(trimmed.error.empty() && near(trimmed.startA, 10, 0.03) && near(trimmed.duration, 6, 0.03));
  const auto tail = compareTracking(a, {25, 90, true}, b);
  CHECK(tail.error.empty() && near(tail.duration, 5, 0.03));
  const auto moved = compareTracking(a, {0, 8, false}, b);
  CHECK(moved.error.empty() && near(moved.startA, 10, 0.03) && near(moved.duration, 8, 0.03));

  CHECK(compareTracking(a, {1, 5, true}, b).error == "Run A has no reference in this part");
  CHECK(compareTracking(Vehicle{}, {0, 5, true}, b).error == "Run A has no reference");
  CHECK(compareTracking(a, {12, 20, true}, Vehicle{}).error == "Run B has no reference");

  // Run B stops early, or crashes while its reference goes on.
  const auto early = compareTracking(a, {10, 20, true}, tracker(15, 0.1f));
  CHECK(early.measures.empty() && early.error.find("only 5.0 s") != std::string::npos);
  Vehicle crashed = b;
  const size_t kept = crashed.odometry.lower(115);
  crashed.odometry.t.resize(kept), crashed.odometry.v.resize(kept);
  CHECK(compareTracking(a, {10, 20, true}, crashed).error.find("no position") != std::string::npos);

  // A short gap in the reference is allowed, a long one is not.
  const auto withGap = [&](double length) {
    Vehicle v;
    v.odometry = a.odometry;
    for (size_t i = 0; i < a.reference.size(); ++i)
      if (const double t = a.reference.t[i]; t < 14 || t > 14 + length) v.reference.add(t, a.reference.v[i]);
    return compareTracking(v, {10, 20, true}, b);
  };
  CHECK(withGap(1.5).error.empty());
  CHECK(!withGap(5).error.empty());
}

void topicNames() {
  const Topics topics;
  const auto status = topics.match("/px4_2/fmu/out/vehicle_status_v4", "px4_msgs/msg/VehicleStatus");
  CHECK(status && status->role == Role::Status && status->vehicle == "/px4_2" && status->version == 4);
  CHECK(topics.match("/fmu/out/vehicle_odometry", "px4_msgs/msg/VehicleOdometry")->vehicle.empty());
  CHECK(!topics.match("/fmu/out/vehicle_odometry", "nav_msgs/msg/Odometry"));
  CHECK(!topics.match("/px4_1/obstacles", "visualization_msgs/msg/MarkerArray"));
  Topics custom;
  CHECK(custom.rename("force", "/hosm/force") && !custom.rename("nope", "/x"));
  CHECK(!custom.match("/cells", "sensor_msgs/msg/PointCloud2"));  // no default name
  CHECK(custom.rename("map", "cells") && custom.match("/cells", "sensor_msgs/msg/PointCloud2")->role == Role::Map);
  CHECK(!custom.match("/uav/planner/plan", "my_msgs/msg/Plan"));
  CHECK(custom.rename("plan", "/uav/planner/plan") && custom.match("/uav/planner/plan", "my_msgs/msg/Plan")->role == Role::Plan);
  std::string error;
  CHECK(tomlToJson("domain = 42\n[topics]\nmap = '/cells'\n", error).find("\"/cells\"") != std::string::npos && error.empty());
  CHECK(tomlToJson("name = 'a'\ntask = \n", error).empty() && error.rfind("line 2", 0) == 0);
  CHECK(custom.match("/d1/hosm/force", "geometry_msgs/msg/Vector3Stamped")->vehicle == "/d1");
}

void trimming() {
  Dataset d;
  DemoVehicle vehicle;
  for (long i = 0; i < 6000; ++i) {
    addDemoTick(d, "", vehicle, 0, i);
    d.trim(d.end() - 20);
  }
  CHECK(d.end() - d.start() >= 19.9 && d.end() - d.start() < 30);
  CHECK(!d.obstacles.empty());
}

void exporting() {
  Dataset d;
  for (long i = 0; i < 100; ++i) addDemoTick(d, "", {}, 100, i);
  const std::string csv = std::filesystem::temp_directory_path() / "flightdeck_test.csv";
  CHECK(exportCsv(d.vehicles[""], 100, 101, csv).empty());
  std::ifstream in(csv);
  std::string line;
  int lines = 0;
  long commas = 0;
  while (std::getline(in, line)) {
    const long n = std::count(line.begin(), line.end(), ',');
    CHECK(!lines || n == commas);
    commas = n;
    ++lines;
  }
  CHECK(lines == 101);
  std::filesystem::remove(csv);
  CHECK(!exportCsv(d.vehicles[""], 500, 600, csv).empty());
  CHECK(!exportCsv(d.vehicles[""], 100, 101, "/nonexistent/x.csv").empty());
}

// Frames produced by pymavlink, so the decoder is checked against another implementation.
void mavlink(const std::string& path) {
  const Opened opened = openRecording(path);
  const auto d = opened.run;
  CHECK(d && opened.error.empty() && opened.warnings.empty());
  CHECK(d->flying() == (std::vector<std::string>{"MAV 1", "MAV 2"}));
  const Vehicle& v = d->vehicles.at("MAV 1");
  const double t = v.end();
  const Odometry* o = v.odometry.at(t);
  CHECK(o && near(o->position.x, 1.5, 1e-6) && near(o->position.y, -2.5, 1e-6) && near(o->position.z, -3.5, 1e-6));
  CHECK(near(o->velocity.y, 0.2, 1e-6));
  CHECK(near(v.value(Signal::TrackingError, t), 10, 0.01));
  const Euler e = toEuler(v.attitude.at(t)->q);
  CHECK(near(e.roll, 0.1 * kRadToDeg, 0.01) && near(e.pitch, -0.2 * kRadToDeg, 0.01) && near(e.yaw, 0.3 * kRadToDeg, 0.01));
  CHECK(near(v.value(Signal::YawRate, t), 0.6 * kRadToDeg, 0.01));
  CHECK(near(v.value(Signal::Thrust, t), 55, 0.01));
  CHECK(std::isnan(v.value(Signal::Frequency, t)));
  CHECK(v.status.v.back().armed && v.status.v.back().mode == "OFFBOARD");
  CHECK(near(v.battery.v.back(), 0.77, 1e-6));
  CHECK(v.gps.v.back().fix == 3 && v.gps.v.back().satellites == 17);
  CHECK(v.estimatorOk.v.back() == 1);
  // System 2 sends ODOMETRY only, yawed 90 degrees and moving forward: forward is east.
  const Vehicle& w = d->vehicles.at("MAV 2");
  CHECK(near(w.odometry.v.back().velocity.x, 0, 1e-5) && near(w.odometry.v.back().velocity.y, 2, 1e-5));
  // One frame in ten was dropped from system 1.
  CHECK(near(v.packetLoss.v.back(), 10, 4));
}

// The checksum does not cover the log's timestamps, so a damaged one must not stretch the flight.
void damagedTimestamp(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::vector<char> bytes{std::istreambuf_iterator<char>(in), {}};
  bytes[0] = 0x7F;
  const std::string copy = std::filesystem::temp_directory_path() / "flightdeck_test.tlog";
  std::ofstream(copy, std::ios::binary).write(bytes.data(), long(bytes.size()));
  const Opened o = openRecording(copy);
  const auto d = o.run;
  std::filesystem::remove(copy);
  CHECK(d && o.warnings == std::vector<std::string>{kDamaged} && d->end() - d->start() < 10);
}

MavFrame frame(uint32_t message, uint32_t bootMs) {
  MavFrame f;
  f.system = f.component = 1;
  f.message = message;
  std::memcpy(f.payload.data(), &bootMs, 4);
  return f;
}

// The autopilot reboots after a dropout, and its clock starts again from zero.
void autopilotRestart() {
  MavDecoder decoder;
  Dataset d;
  for (int i = 0; i < 400; ++i) {
    decoder.apply(frame(32, uint32_t(i < 200 ? 90000 + i * 50 : 500 + (i - 200) * 50)), 1000 + i * 0.05 + (i < 200 ? 0 : 3), d);
  }
  CHECK(d.vehicles.at("MAV 1").odometry.size() == 400);
  CHECK(near(d.end() - d.start(), 22.95, 0.01));
}

// Latitude and longitude stand in for a local position until one arrives.
void globalPosition() {
  MavDecoder decoder;
  Dataset d;
  const auto global = [&](double lat, double lon, uint32_t bootMs) {
    MavFrame f = frame(33, bootMs);
    const int32_t fields[] = {int32_t(std::lround(lat * 1e7)), int32_t(std::lround(lon * 1e7)), 0, 7000};
    const int16_t speed[] = {300, 400, -50};
    std::memcpy(f.payload.data() + 4, fields, sizeof fields);
    std::memcpy(f.payload.data() + 20, speed, sizeof speed);
    decoder.apply(f, 100 + bootMs / 1000.0, d);
  };
  global(0, 179.99999, 0);
  global(0.00001, -179.99999, 100);  // across the antimeridian
  global(91, 0, 200);
  const auto& odometry = d.vehicles.at("MAV 1").odometry;
  CHECK(odometry.size() == 2);
  const Odometry o = odometry.v.back();
  CHECK(near(o.position.x, 1.112, 0.01) && near(o.position.y, 2.224, 0.01) && near(o.position.z, -7, 1e-6));
  CHECK(near(o.velocity.x, 3, 1e-6) && near(o.velocity.y, 4, 1e-6) && near(o.velocity.z, -0.5, 1e-6));
  decoder.apply(frame(32, 300), 100.3, d);  // LOCAL_POSITION_NED
  global(0, 179, 400);
  CHECK(odometry.size() == 1);
}

// The interface the iPhone app uses must give the same numbers.
void cInterface(const std::string& dir) {
  char error[200] = "";
  CHECK(!fd_run_open("/dev/null", error, sizeof error) && std::string(error).ends_with(" /dev/null"));
  fd_run* tlog = fd_run_open((dir + "/mavlink.tlog").c_str(), error, sizeof error);
  CHECK(tlog && fd_run_vehicles(tlog) == 2 && std::string(fd_run_vehicle(tlog, 1)) == "MAV 2");
  fd_run_free(tlog);

  fd_run* run = fd_run_open((dir + "/flight.ulg").c_str(), error, sizeof error);
  CHECK(run);
  const double from = fd_run_start(run), to = fd_run_end(run);
  const auto direct = openRecording(dir + "/flight.ulg").run;
  const Stats stats = segmentStats(direct->vehicles.at(""), from, to);
  CHECK(fd_run_stats(run, from, to).rmse == stats.rmse && stats.rmse > 1);
  fd_state state{};
  CHECK(fd_run_state(run, 14.95, &state) & FD_POSITION);
  CHECK(near(state.east, 1.99, 1e-5) && near(state.yaw, 90, 0.01) && std::string(state.mode) == "OFFBOARD");
  CHECK(fd_run_has(run, 0) && !fd_run_has(run, 8));

  double t[64], value[64], low = 1e9, high = -1e9, keptLow = 1e9, keptHigh = -1e9;
  for (double v : direct->vehicles.at("").curve(Signal::RollRate, from, to).v) low = std::min(low, v), high = std::max(high, v);
  const size_t n = fd_run_curve(run, int(Signal::RollRate), from, to, t, value, 64);
  CHECK(n > 8 && n <= 64);
  for (size_t i = 0; i < n; ++i) {
    CHECK(!i || t[i] > t[i - 1]);
    keptLow = std::min(keptLow, value[i]), keptHigh = std::max(keptHigh, value[i]);
  }
  CHECK(keptLow == low && keptHigh == high);
  float path[30];
  CHECK(fd_run_path(run, false, from, to, path, 10) == 10 && near(path[28], 1.99, 1e-5));
  double offset = 1, residual = 1;
  CHECK(!fd_run_match(run, to - 3, to, run, &offset, &residual) && near(residual, 0, 0.02));
  CHECK(fd_run_match(run, from, from, run, &offset, &residual));
  fd_run_free(run);
}

void damagedFrames(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(in), {}};
  size_t whole = 0, damaged = 0;
  const auto count = [&](size_t& n) { return [&n](MavFrame&& f) { n += f.message == 32; }; };
  MavParser one, bytewise, broken;
  one.feed(bytes.data(), bytes.size(), count(whole));
  size_t split = 0;
  for (uint8_t b : bytes) bytewise.feed(&b, 1, count(split));
  CHECK(whole > 10 && split == whole);
  for (size_t i = 0; i < bytes.size(); i += 97) bytes[i] ^= 0x55;
  broken.feed(bytes.data(), bytes.size(), count(damaged));
  CHECK(damaged < whole);
}
// Written from the format specification, and read back by pyulog when it was made.
void ulog(const std::string& path) {
  const Opened o = openRecording(path);
  const auto d = o.run;
  CHECK(d && o.warnings == std::vector<std::string>{kDamaged});
  const Vehicle& v = d->vehicles.at("");
  // 200 positions, less one cut short by the crash data and one lost to damage. The invalid first
  // one and the second estimator's copies are ignored.
  CHECK(v.odometry.size() == 197);
  CHECK(near(v.odometry.t.back(), 14.95, 1e-6) && near(v.odometry.v.back().position.y, 1.99, 1e-5));
  CHECK(near(v.value(Signal::TrackingError, 14.95), 10, 0.01));
  CHECK(near(toEuler(v.attitude.v.back().q).yaw, 90, 0.01));
  CHECK(near(v.value(Signal::RollRate, 14.95), 0.5 * kRadToDeg, 0.01));
  CHECK(near(v.value(Signal::Thrust, 14.95), 60, 0.01));
  CHECK(std::isnan(v.value(Signal::Frequency, 14.95)));
  CHECK(v.status.v.back().armed && v.status.v.back().mode == "OFFBOARD");
}

// The content decides the format, and what is wrong with a file is said once.
void opening(const std::string& dir) {
  namespace fs = std::filesystem;
  const fs::path at = fs::temp_directory_path() / ("flightdeck_open_" + std::to_string(getpid()));
  fs::create_directories(at / "folder.ulg");
  const auto read = [](const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string{std::istreambuf_iterator<char>(in), {}};
  };
  const auto write = [&](const char* name, const std::string& bytes) {
    std::ofstream(at / name, std::ios::binary) << bytes;
    return openRecording(at / name);
  };
  const auto warns = [](const Opened& o, const char* what) { return std::count(o.warnings.begin(), o.warnings.end(), what) == 1; };
  const std::string ulg = read(dir + "/flight.ulg"), tlog = read(dir + "/mavlink.tlog");
  for (const char* name : {"a.ulg", "a.tlog", "a.mcap", "a"}) {
    CHECK(write(name, ulg).run && write(name, ulg).run->vehicles.count(""));
    CHECK(write(name, tlog).run && write(name, tlog).run->vehicles.count("MAV 1"));
  }
  CHECK(!warns(write("whole", ulg), kCutShort) && write("whole", tlog).warnings.empty());
  CHECK(warns(write("cut", ulg.substr(0, ulg.size() - 5)), kCutShort));
  CHECK(warns(write("cut", tlog.substr(0, tlog.size() - 5)), kCutShort));

  std::string noise(100000, 0);
  unsigned seed = 1;
  for (char& c : noise) c = char((seed = seed * 1103515245 + 12345) >> 16);
  for (const Opened& o : {write("empty.ulg", ""), write("noise.tlog", noise), openRecording(at / "folder.ulg")})
    CHECK(!o.run && o.warnings.empty() && o.error.find("Not a recording") == 0);
  CHECK(openRecording(at / "missing").error == "Could not open this file");
  CHECK(!write("header.ulg", ulg.substr(0, 10)).error.empty());

  // A bag needs the reader that the ROS 2 build plugs in.
  const std::string bag = std::string(kMcapMagic) + "rest";
  CHECK(write("bag.ulg", bag).error.find("needs a build with ROS 2") != std::string::npos);
  OpenOptions options;
  options.bag = [](const std::string&) { return Opened{std::make_shared<Dataset>(), {"read"}, ""}; };
  CHECK(openRecording(at / "bag.ulg", options).warnings == std::vector<std::string>{"read"});
  std::ofstream(at / "folder.ulg" / "metadata.yaml") << "x";
  CHECK(openRecording(at / "folder.ulg", options).run);
  options.lemniscate = Lemniscate{};
  options.bag = [](const std::string&) -> Opened { throw std::runtime_error("broken"); };
  CHECK(openRecording(at / "bag.ulg", options).error.find("broken") != std::string::npos);

  // No damage may end the program.
  for (const std::string& good : {ulg, tlog})
    for (unsigned k = 0; k < 300; ++k) {
      std::string bad = good.substr(0, good.size() - k * good.size() / 400);
      for (unsigned i = 0; i < 1 + k % 40; ++i) {
        seed = seed * 1103515245 + 12345;
        bad[(seed >> 8) % bad.size()] = char(seed >> 20);
      }
      const Opened o = write("bad", bad);
      CHECK(bool(o.run) == o.error.empty());
    }
  fs::remove_all(at);
}

void lemniscate() {
  const Lemniscate shape;
  Vehicle v;
  v.status.add(0, {true, "OFFBOARD"});
  v.status.add(40, {true, "LAND"});
  // Climbs at 0.5 m/s, so it passes 1.8 m at 3.6 s, then flies the figure perfectly.
  for (int i = 0; i < 500; ++i) {
    const double t = i * 0.1 + 0.05;
    v.odometry.add(t, {t < 3.6 ? Vec3{0, 0, float(-0.5 * t)} : shape.at(t - 3.6), {}});
  }
  v.reference.add(v.start(), {9, 9, 9});  // PX4's hold point before the climb is replaced
  CHECK(addLemniscate(v, shape));
  CHECK(v.reference.v.front().x < 1);
  CHECK(near(v.reference.t.front(), 3.6, 0.06) && near(v.reference.t.back(), 40, 0.05));
  CHECK(segmentStats(v, 4, 39).rmse < 12);
  Vehicle grounded;
  grounded.status.add(0, {true, "OFFBOARD"});
  grounded.odometry.add(1, {});
  CHECK(!addLemniscate(grounded, shape));
}
}  // namespace

int main(int argc, char** argv) {
  CHECK(argc == 2);
  errorsAndFrequency();
  events();
  attitude();
  matching();
  comparing();
  topicNames();
  trimming();
  exporting();
  const std::string tlog = std::string(argv[1]) + "/mavlink.tlog";
  mavlink(tlog);
  damagedFrames(tlog);
  damagedTimestamp(tlog);
  ulog(std::string(argv[1]) + "/flight.ulg");
  opening(argv[1]);
  lemniscate();
  autopilotRestart();
  globalPosition();
  cInterface(argv[1]);
  std::puts("ok");
}
