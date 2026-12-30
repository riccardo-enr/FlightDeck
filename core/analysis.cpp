#include "analysis.hpp"

#include <cstdio>
#include <fstream>
#include <iomanip>

namespace fd {

namespace {
constexpr double kMaxResidual = 0.25;   // m; above this the runs flew different references
constexpr double kTieTolerance = 0.02;  // m; offsets this close to the best are equally good

struct Table {
  std::vector<std::string> names;
  std::vector<std::vector<double>> columns;
};

Table tabulate(const Vehicle& v, double from, double to) {
  Table table;
  const size_t lo = v.odometry.lower(from), hi = v.odometry.upper(to);
  const auto add = [&](const char* name, auto f) {
    std::vector<double> column;
    column.reserve(hi - lo);
    for (size_t i = lo; i < hi; ++i) column.push_back(f(v.odometry.t[i], v.odometry.v[i]));
    table.names.push_back(name);
    table.columns.push_back(std::move(column));
  };
  using O = const Odometry&;
  const auto reference = [&](double t) { return v.referenceAt(t).value_or(Vec3{NAN, NAN, NAN}); };
  const auto euler = [&](double t) {
    const Attitude* a = v.attitude.at(t);
    return a ? toEuler(a->q) : Euler{kNaN, kNaN, kNaN};
  };
  add("time_s", [&](double t, O) { return t - v.odometry.t[lo]; });
  add("timestamp_s", [](double t, O) { return t; });
  add("north_m", [](double, O o) { return o.position.x; });
  add("east_m", [](double, O o) { return o.position.y; });
  add("down_m", [](double, O o) { return o.position.z; });
  add("ref_north_m", [&](double t, O) { return reference(t).x; });
  add("ref_east_m", [&](double t, O) { return reference(t).y; });
  add("ref_down_m", [&](double t, O) { return reference(t).z; });
  add("vel_north_mps", [](double, O o) { return o.velocity.x; });
  add("vel_east_mps", [](double, O o) { return o.velocity.y; });
  add("vel_down_mps", [](double, O o) { return o.velocity.z; });
  add("roll_deg", [&](double t, O) { return euler(t).roll; });
  add("pitch_deg", [&](double t, O) { return euler(t).pitch; });
  add("yaw_deg", [&](double t, O) { return euler(t).yaw; });
  for (int s = 0; s < kSignalCount; ++s)
    add(info(Signal(s)).column, [&](double t, O) { return v.value(Signal(s), t); });
  return table;
}
}  // namespace

Curve thin(const Curve& c, size_t limit) {
  std::vector<size_t> valid;
  for (size_t i = 0; i < c.t.size(); ++i)
    if (!std::isnan(c.v[i])) valid.push_back(i);
  Curve out;
  const auto keep = [&](size_t i) { out.t.push_back(c.t[i]), out.v.push_back(c.v[i]); };
  if (valid.size() <= limit) {
    for (size_t i : valid) keep(i);
    return out;
  }
  const size_t stretches = limit / 2;
  for (size_t s = 0; s < stretches; ++s) {
    const auto first = valid.begin() + long(s * valid.size() / stretches);
    const auto last = valid.begin() + long((s + 1) * valid.size() / stretches);
    const auto [low, high] = std::minmax_element(first, last, [&](size_t a, size_t b) { return c.v[a] < c.v[b]; });
    keep(std::min(*low, *high));
    if (*low != *high) keep(std::max(*low, *high));
  }
  return out;
}

Stats segmentStats(const Vehicle& v, double from, double to) {
  Stats s;
  double xy = 0, z = 0;
  size_t next = v.reference.upper(from);
  for (size_t i = v.odometry.lower(from), n = v.odometry.upper(to); i < n; ++i) {
    const auto r = v.referenceAt(v.odometry.t[i], next);
    if (!r) continue;
    const Vec3 e = v.odometry.v[i].position - *r;
    xy += double(e.x) * e.x + double(e.y) * e.y;
    z += double(e.z) * e.z;
    if (const double cm = e.norm() * 100; !s.samples || cm > s.peak) {
      s.peak = cm;
      s.peakTime = v.odometry.t[i];
    }
    ++s.samples;
  }
  if (s.samples) {
    const double n = double(s.samples);
    s.rmse = std::sqrt((xy + z) / n) * 100;
    s.rmseXY = std::sqrt(xy / n) * 100;
    s.rmseZ = std::sqrt(z / n) * 100;
  }
  double sum = 0;
  const Curve solver = v.curve(Signal::SolverTime, from, to);
  for (double ms : solver.v) {
    sum += ms;
    s.solverPeak = std::isnan(s.solverPeak) ? ms : std::max(s.solverPeak, ms);
  }
  if (!solver.v.empty()) s.solverMean = sum / double(solver.v.size());
  sum = 0;
  size_t n = 0;
  for (double hz : v.curve(Signal::Frequency, from, to).v)
    if (!std::isnan(hz)) sum += hz, ++n;
  if (n) s.frequencyMean = sum / double(n);
  return s;
}

namespace {
// The highest point of each stretch above the threshold. Stretches under a second apart are one.
void addPeaks(std::vector<Event>& events, const Curve& c, Event::Kind kind, const char* name,
              const char* unit, double factor, double margin) {
  std::vector<double> values;
  for (double v : c.v) if (!std::isnan(v)) values.push_back(v);
  if (values.size() < 20) return;
  std::nth_element(values.begin(), values.begin() + long(values.size() / 2), values.end());
  const double median = values[values.size() / 2], threshold = std::max(median * factor, median + margin);
  std::vector<std::pair<double, double>> peaks;  // value, time
  double lastAbove = -1e18;
  for (size_t i = 0; i < c.t.size(); ++i) {
    if (!(c.v[i] > threshold)) continue;
    if (c.t[i] - lastAbove > 1) peaks.emplace_back(c.v[i], c.t[i]);
    else if (c.v[i] > peaks.back().first) peaks.back() = {c.v[i], c.t[i]};
    lastAbove = c.t[i];
  }
  std::sort(peaks.rbegin(), peaks.rend());
  if (peaks.size() > 6) peaks.resize(6);
  for (const auto& [value, t] : peaks) {
    char text[64];
    std::snprintf(text, sizeof text, "%s %.*f %s", name, value < 10 ? 1 : 0, value, unit);
    events.push_back({kind, t, text});
  }
}
}  // namespace

std::vector<Event> findEvents(const Vehicle& v) {
  std::vector<Event> events;
  if (!v.flying()) return events;
  addPeaks(events, v.curve(Signal::TrackingError, v.start(), v.end()), Event::ErrorPeak, "Error peak", "cm", 2.5, 5);
  addPeaks(events, v.curve(Signal::SolverTime, v.start(), v.end()), Event::SlowSolve, "Slow solve", "ms", 1.6, 2);
  for (size_t i = 1; i < v.status.size(); ++i) {
    const Status &before = v.status.v[i - 1], &now = v.status.v[i];
    if (now.armed != before.armed) events.push_back({Event::Mode, v.status.t[i], now.armed ? "Armed" : "Disarmed"});
    if (now.mode != before.mode) events.push_back({Event::Mode, v.status.t[i], now.mode});
  }
  const auto& times = v.odometry.t;
  for (size_t i = 1; i < times.size(); ++i)
    if (times[i] - times[i - 1] > 1) {
      char text[64];
      std::snprintf(text, sizeof text, "No position for %.1f s", times[i] - times[i - 1]);
      events.push_back({Event::Gap, times[i - 1], text});
    }
  std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.t < b.t; });
  return events;
}

MatchResult matchSegment(const Vehicle& a, double from, double to, const Vehicle& b) {
  if (to - from < 0.5) return {{}, "Select a segment of at least half a second"};
  std::vector<std::pair<double, Vec3>> probe;
  for (int i = 0; i <= 100; ++i) {
    const double t = from + (to - from) * i / 100;
    if (const auto r = a.referenceAt(t)) probe.emplace_back(t, *r);
  }
  if (probe.size() < 80) return {{}, "Run A has no reference for much of this segment"};
  if (b.reference.empty()) return {{}, "Run B has no reference"};
  const double lo = b.reference.t.front() - probe.front().first;
  const double hi = b.reference.t.back() - probe.back().first;
  if (hi < lo) return {{}, "Run B is shorter than this segment"};

  const auto cost = [&](double offset) {
    double sum = 0;
    for (const auto& [t, r] : probe) {
      const auto other = b.referenceAt(t + offset);
      if (!other) return std::numeric_limits<double>::infinity();
      sum += (*other - r).norm();
    }
    return sum / double(probe.size());
  };
  // Local search around an offset, halving the step down to about a millisecond.
  const auto refine = [&](double offset) {
    double best = cost(offset);
    for (double step = 0.05; step > 0.0005; step /= 2)
      for (double candidate : {offset - step, offset + step})
        if (const double c = candidate >= lo && candidate <= hi
                                 ? cost(candidate) : std::numeric_limits<double>::infinity();
            c < best)
          best = c, offset = candidate;
    return Match{offset, best};
  };

  // Offsets only increase here, so each probe walks once through run B's reference.
  const long steps = long((hi - lo) / 0.1) + 1;
  std::vector<double> costs(size_t(steps) + 1, 0);
  for (const auto& [t, r] : probe) {
    size_t next = b.reference.upper(t + lo);
    for (size_t i = 0; i < costs.size(); ++i) {
      const auto other = b.referenceAt(t + std::min(lo + 0.1 * double(i), hi), next);
      costs[i] += other ? (*other - r).norm() : std::numeric_limits<double>::infinity();
    }
  }
  for (double& c : costs) c /= double(probe.size());
  std::optional<Match> best;
  std::vector<Match> minima;
  for (size_t i = 0; i < costs.size(); ++i) {
    if (!std::isfinite(costs[i]) || (i && costs[i - 1] < costs[i]) ||
        (i + 1 < costs.size() && costs[i + 1] < costs[i]))
      continue;
    // A long constant reference has a flat cost; refining its first point is enough.
    if (i && costs[i - 1] == costs[i]) continue;
    minima.push_back(refine(std::min(lo + 0.1 * double(i), hi)));
    const Match& found = minima.back();
    if (!best || found.residual < best->residual) best = found;
    // No residual is below zero, so nothing later can beat this by more than the tolerance. It is
    // the answer unless an earlier one is about as good. Periodic references stop here early.
    if (found.residual <= kTieTolerance &&
        std::none_of(minima.begin(), minima.end() - 1,
                     [&](const Match& m) { return m.residual <= found.residual + kTieTolerance; }))
      return {found, ""};
  }
  if (!best || best->residual > kMaxResidual)
    return {{}, "Run B never follows the reference flown in this segment"};
  for (const Match& m : minima)
    if (m.residual <= best->residual + kTieTolerance) return {m, ""};
  return {best, ""};
}

std::string exportCsv(const Vehicle& v, double from, double to, const std::string& path) {
  const Table table = tabulate(v, from, to);
  if (table.columns[0].empty()) return "There is no position data in this segment";
  std::ofstream out(path);
  for (size_t c = 0; c < table.names.size(); ++c) out << (c ? "," : "") << table.names[c];
  out << '\n' << std::fixed;
  for (size_t row = 0; row < table.columns[0].size(); ++row) {
    for (size_t c = 0; c < table.columns.size(); ++c) {
      if (c) out << ',';
      const double x = table.columns[c][row];
      if (!std::isnan(x)) out << std::setprecision(6) << x;  // an empty cell means no data
    }
    out << '\n';
  }
  out.close();
  return out ? "" : "Could not write " + path;
}

}  // namespace fd
