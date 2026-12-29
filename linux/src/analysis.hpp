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
// Error is |position - reference| at each odometry sample.
Stats segmentStats(const Vehicle& v, double from, double to);

struct Match {
  double offset = 0;    // add to a time in run A to get the matching time in run B
  double residual = 0;  // mean distance between the two references, metres
};
// Finds where run B follows the reference that run A followed in [from, to]. Takes the earliest
// match, because a periodic reference has many. Returns an explanation if there is none.
struct MatchResult { std::optional<Match> match; std::string error; };
MatchResult matchSegment(const Vehicle& a, double from, double to, const Vehicle& b);

// One row per odometry sample, other signals held from their latest message. Return "" on success.
std::string exportCsv(const Vehicle& v, double from, double to, const std::string& path);
std::string exportMat(const Vehicle& v, double from, double to, const std::string& path);

}  // namespace fd
