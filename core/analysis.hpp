// Run statistics, segment matching and export.
#pragma once

#include "dataset.hpp"

namespace fd {

struct Stats {
  size_t samples = 0;
  double rmse = kNaN, rmseXY = kNaN, rmseZ = kNaN, peak = kNaN;  // cm
  double peakTime = kNaN;
  double solverMean = kNaN, solverPeak = kNaN;  // ms
  double frequencyMean = kNaN;                  // Hz
};
// Drops NaN and keeps at most `limit` points: the lowest and highest value of each stretch.
Curve thin(const Curve& c, size_t limit);

// Error is |position - reference| at each odometry sample.
Stats segmentStats(const Vehicle& v, double from, double to);

// A moment worth looking at, found automatically.
struct Event {
  enum Kind { ErrorPeak, SlowSolve, Mode, Gap } kind;
  double t = 0;
  std::string label;
};
// In time order. Peaks are the worst few that stand well above the flight's median.
std::vector<Event> findEvents(const Vehicle& v);

struct Match {
  double offset = 0;    // add to a time in run A to get the matching time in run B
  double residual = 0;  // mean distance between the two references, metres
};
// Finds where run B follows the reference that run A followed in [from, to]. Takes the earliest
// match, because a periodic reference has many. Returns an explanation if there is none.
struct MatchResult { std::optional<Match> match; std::string error; };
MatchResult matchSegment(const Vehicle& a, double from, double to, const Vehicle& b);

// One row per odometry sample, other signals held from their latest message. Returns "" on success.
std::string exportCsv(const Vehicle& v, double from, double to, const std::string& path);

}  // namespace fd
