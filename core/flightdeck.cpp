#include "flightdeck.h"

#include <cstdio>
#include <deque>
#include <exception>
#include <fstream>

#include "analysis.hpp"
#include "mavlink.hpp"
#include "ulog.hpp"

using namespace fd;

struct fd_live {
  MavDecoder decoder;
  Dataset data;
  std::deque<std::pair<double, MavFrame>> frames;
};

struct fd_run {
  std::shared_ptr<Dataset> data;
  std::vector<std::string> names;
  Vehicle* vehicle = nullptr;
  std::vector<Event> events;
  std::string error;
};

namespace {
void set(fd_state& s, const Status& v) { s.armed = v.armed, s.mode = v.mode.c_str(); }
void set(fd_state& s, const Gps& v) { s.fix = v.fix, s.satellites = v.satellites; }
void set(fd_state& s, const Attitude& v) {
  const Euler e = toEuler(v.q);
  s.roll = e.roll, s.pitch = e.pitch, s.yaw = e.yaw;
}
void set(fd_state& s, const Odometry& v) {
  s.north = v.position.x, s.east = v.position.y, s.down = v.position.z;
  s.velNorth = v.velocity.x, s.velEast = v.velocity.y, s.velDown = v.velocity.z;
}
void set(fd_state& s, float battery) { s.battery = double(battery) * 100; }

constexpr double kLiveHistory = 10;  // s; the app keeps its own
}  // namespace

extern "C" {

fd_live* fd_live_new() { return new fd_live; }
void fd_live_free(fd_live* live) { delete live; }

void fd_live_feed(fd_live* live, const uint8_t* bytes, size_t size, int system, double now) {
  MavParser().feed(bytes, size, [&](MavFrame&& f) {
    const bool flagged = f.raw[0] == 0xFD && f.raw[2];  // signed, or something newer
    if (f.system == system && !flagged) live->frames.emplace_back(now, std::move(f));
  });
}

int fd_live_next(fd_live* live, fd_state* state) {
  while (!live->frames.empty()) {
    const auto [now, frame] = std::move(live->frames.front());
    live->frames.pop_front();
    const std::string name = "MAV " + std::to_string(frame.system);
    const auto sizes = [&]() -> std::array<size_t, 5> {
      const auto it = live->data.vehicles.find(name);
      if (it == live->data.vehicles.end()) return {};
      const Vehicle& v = it->second;
      return {v.status.size(), v.battery.size(), v.gps.size(), v.attitude.size(), v.odometry.size()};
    };
    live->data.trim(now - kLiveHistory);
    const auto before = sizes();
    live->decoder.apply(frame, now, live->data);
    const auto after = sizes();
    int changed = 0;
    // Not `>`: positions start over when a better source appears.
    for (size_t i = 0; i < after.size(); ++i) changed |= int(after[i] != before[i]) << i;
    if (!changed) continue;
    const Vehicle& v = live->data.vehicles.at(name);
    if (changed & FD_STATUS) set(*state, v.status.v.back());
    if (changed & FD_BATTERY) set(*state, v.battery.v.back());
    if (changed & FD_GPS) set(*state, v.gps.v.back());
    if (changed & FD_ATTITUDE) set(*state, v.attitude.v.back());
    if (changed & FD_POSITION) {
      set(*state, v.odometry.v.back());
      state->localPosition = frame.message != 33;  // GLOBAL_POSITION_INT
    }
    state->mavlink = frame.raw[0] == 0xFD ? 2 : 1;
    return changed;
  }
  return 0;
}

fd_run* fd_run_open(const char* path, char* error, size_t errorSize) {
  std::string reason;
  try {
    char magic[4] = {};
    std::ifstream(path, std::ios::binary).read(magic, 4);
    auto run = std::make_unique<fd_run>();
    run->data = std::string(magic, 4) == "ULog" ? loadUlog(path, reason) : loadTlog(path, reason);
    if (run->data) {
      run->names = run->data->flying();
      if (!run->names.empty()) {
        fd_run_select(run.get(), 0);
        return run.release();
      }
      reason = "No vehicle telemetry in " + std::string(path);
    }
  } catch (const std::exception& e) {
    reason = std::string("Could not read ") + path + ": " + e.what();
  }
  std::snprintf(error, errorSize, "%s", reason.c_str());
  return nullptr;
}
void fd_run_free(fd_run* run) { delete run; }

int fd_run_vehicles(const fd_run* run) { return int(run->names.size()); }
const char* fd_run_vehicle(const fd_run* run, int index) { return run->names.at(size_t(index)).c_str(); }
void fd_run_select(fd_run* run, int vehicle) {
  run->vehicle = &run->data->vehicles.at(run->names.at(size_t(vehicle)));
  run->events = findEvents(*run->vehicle);
}

double fd_run_start(const fd_run* run) { return run->vehicle->start(); }
double fd_run_end(const fd_run* run) { return run->vehicle->end(); }

int fd_run_state(fd_run* run, double t, fd_state* state) {
  const Vehicle& v = *run->vehicle;
  int known = 0;
  const auto read = [&](const auto& series, double maxAge, int part) {
    if (const auto* value = series.at(t, maxAge)) set(*state, *value), known |= part;
  };
  read(v.status, 1e9, FD_STATUS);  // logged when it changes
  read(v.battery, 10, FD_BATTERY);
  read(v.gps, 5, FD_GPS);
  read(v.attitude, 1, FD_ATTITUDE);
  read(v.odometry, 1, FD_POSITION);
  return known;
}

int fd_signals() { return kSignalCount; }
const char* fd_signal_name(int signal) { return info(Signal(signal)).name; }
const char* fd_signal_unit(int signal) { return info(Signal(signal)).unit; }
bool fd_run_has(const fd_run* run, int signal) { return run->vehicle->has(Signal(signal)); }

size_t fd_run_curve(const fd_run* run, int signal, double from, double to, double* t, double* value, size_t limit) {
  const Curve c = run->vehicle->curve(Signal(signal), from, to);
  std::vector<size_t> valid;
  for (size_t i = 0; i < c.t.size(); ++i)
    if (!std::isnan(c.v[i])) valid.push_back(i);
  size_t n = 0;
  const auto keep = [&](size_t i) { t[n] = c.t[i], value[n] = c.v[i], ++n; };
  if (valid.size() <= limit) {
    for (size_t i : valid) keep(i);
    return n;
  }
  const size_t stretches = limit / 2;
  for (size_t s = 0; s < stretches; ++s) {
    const auto first = valid.begin() + long(s * valid.size() / stretches);
    const auto last = valid.begin() + long((s + 1) * valid.size() / stretches);
    const auto [low, high] = std::minmax_element(first, last, [&](size_t a, size_t b) { return c.v[a] < c.v[b]; });
    keep(std::min(*low, *high));
    if (*low != *high) keep(std::max(*low, *high));
  }
  return n;
}

size_t fd_run_path(const fd_run* run, bool reference, double from, double to, float* ned, size_t limit) {
  const Vehicle& v = *run->vehicle;
  const size_t lo = reference ? v.reference.lower(from) : v.odometry.lower(from);
  const size_t hi = reference ? v.reference.upper(to) : v.odometry.upper(to);
  if (hi <= lo || !limit) return 0;
  const size_t count = hi - lo, n = std::min(count, limit);
  for (size_t k = 0; k < n; ++k) {
    // Evenly spread, always including the last point.
    const size_t i = n == 1 ? hi - 1 : lo + k * (count - 1) / (n - 1);
    const Vec3 p = reference ? v.reference.v[i] : v.odometry.v[i].position;
    *ned++ = p.x, *ned++ = p.y, *ned++ = p.z;
  }
  return n;
}

fd_stats fd_run_stats(const fd_run* run, double from, double to) {
  const Stats s = segmentStats(*run->vehicle, from, to);
  return {s.rmse, s.rmseXY, s.rmseZ, s.peak, s.peakTime, s.solverMean, s.solverPeak, s.frequencyMean};
}

int fd_run_events(const fd_run* run) { return int(run->events.size()); }
const char* fd_run_event(const fd_run* run, int index, double* t, int* kind) {
  const Event& e = run->events.at(size_t(index));
  *t = e.t;
  *kind = int(e.kind);
  return e.label.c_str();
}

bool fd_run_rebuild_reference(fd_run* run) {
  if (!addLemniscate(*run->vehicle, Lemniscate{})) return false;
  run->events = findEvents(*run->vehicle);
  return true;
}

const char* fd_run_match(fd_run* a, double from, double to, const fd_run* b, double* offset, double* residual) {
  const MatchResult r = matchSegment(*a->vehicle, from, to, *b->vehicle);
  a->error = r.error;
  if (!r.match) return a->error.c_str();
  *offset = r.match->offset;
  *residual = r.match->residual;
  return nullptr;
}

}  // extern "C"
