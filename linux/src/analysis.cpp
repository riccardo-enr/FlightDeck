#include "analysis.hpp"

#include <cstdint>
#include <cstring>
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
  add("unix_time_s", [](double t, O) { return t; });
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

template <class T>
void put(std::ostream& out, T value) {
  out.write(reinterpret_cast<const char*>(&value), sizeof value);
}

std::string finish(std::ofstream& out, const std::string& path) {
  out.close();
  return out ? "" : "Could not write " + path;
}
}  // namespace

Stats segmentStats(const Vehicle& v, double from, double to) {
  Stats s;
  double xy = 0, z = 0;
  for (size_t i = v.odometry.lower(from), n = v.odometry.upper(to); i < n; ++i) {
    const auto r = v.referenceAt(v.odometry.t[i]);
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

  std::vector<double> costs;
  const long steps = long((hi - lo) / 0.1) + 1;
  for (long i = 0; i <= steps; ++i) costs.push_back(cost(std::min(lo + 0.1 * double(i), hi)));
  std::optional<Match> best;
  std::vector<Match> minima;
  for (size_t i = 0; i < costs.size(); ++i) {
    if (!std::isfinite(costs[i]) || (i && costs[i - 1] < costs[i]) ||
        (i + 1 < costs.size() && costs[i + 1] < costs[i]))
      continue;
    // A long constant reference has a flat cost; refining its first point is enough.
    if (i && costs[i - 1] == costs[i]) continue;
    minima.push_back(refine(std::min(lo + 0.1 * double(i), hi)));
    if (!best || minima.back().residual < best->residual) best = minima.back();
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
  return finish(out, path);
}

// MAT-file level 5, uncompressed: one N x 1 double per column.
std::string exportMat(const Vehicle& v, double from, double to, const std::string& path) {
  const Table table = tabulate(v, from, to);
  if (table.columns[0].empty()) return "There is no position data in this segment";
  std::ofstream out(path, std::ios::binary);
  char header[116];
  std::memset(header, ' ', sizeof header);
  const std::string text = "MATLAB 5.0 MAT-file, created by FlightDeck Linux";
  std::memcpy(header, text.data(), text.size());
  out.write(header, sizeof header);
  put<uint64_t>(out, 0);
  put<uint16_t>(out, 0x0100);
  put<uint16_t>(out, 0x4D49);  // reads "IM" on disk when little-endian
  constexpr uint32_t INT8 = 1, INT32 = 5, UINT32 = 6, DOUBLE = 9, MATRIX = 14, CLASS_DOUBLE = 6;
  for (size_t c = 0; c < table.names.size(); ++c) {
    const std::string& name = table.names[c];
    const auto& data = table.columns[c];
    const uint32_t paddedName = uint32_t((name.size() + 7) / 8 * 8);
    const uint32_t bytes = uint32_t(data.size() * 8);
    put(out, MATRIX);
    put<uint32_t>(out, 16 + 16 + 8 + paddedName + 8 + bytes);
    put(out, UINT32); put<uint32_t>(out, 8); put(out, CLASS_DOUBLE); put<uint32_t>(out, 0);
    put(out, INT32); put<uint32_t>(out, 8); put(out, int32_t(data.size())); put<int32_t>(out, 1);
    put(out, INT8); put(out, uint32_t(name.size()));
    out.write(name.data(), long(name.size()));
    for (size_t i = name.size(); i < paddedName; ++i) out.put(0);
    put(out, DOUBLE); put(out, bytes);
    out.write(reinterpret_cast<const char*>(data.data()), bytes);
  }
  return finish(out, path);
}

}  // namespace fd
