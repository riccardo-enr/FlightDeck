#include "comparison.hpp"

#include <cstdio>

namespace fd {
namespace {
std::string seconds(double s) {
  char text[32];
  std::snprintf(text, sizeof text, "%.1f s", s);
  return text;
}

Comparison refuse(const std::string& why) {
  Comparison c;
  c.error = why;
  return c;
}

Curve errorFromStart(const Vehicle& v, double from, double duration) {
  Curve c = v.curve(Signal::TrackingError, from, from + duration);
  for (double& t : c.t) t -= from;
  return c;
}
}  // namespace

Comparison compareTracking(const Vehicle& a, Wanted wanted, const Vehicle& b) {
  if (a.reference.empty()) return refuse("Run A has no reference");
  if (b.reference.empty()) return refuse("Run B has no reference");
  auto [from, to, selected] = wanted;
  const double first = a.reference.t.front(), last = a.reference.t.back();
  if (!selected && from < first) to += first - from;
  from = std::max(from, first);
  to = std::min(to, last);
  if (from >= to) return refuse("Run A has no reference in this part");
  const double duration = to - from, available = b.reference.t.back() - b.reference.t.front();
  if (available < duration)
    return refuse("Run B follows a reference for only " + seconds(available) + ", and this part of run A lasts " +
                  seconds(duration) + ". Select a shorter part");

  const auto [match, error] = matchSegment(a, from, to, b);
  if (!match) return refuse(error);
  const double fromB = from + match->offset, toB = fromB + duration;
  // A reference can go on after a crash. Stopping early must not make a run look better.
  constexpr double kSlack = 0.5;  // s
  if (b.odometry.empty() || b.odometry.t.front() > fromB + kSlack || b.odometry.t.back() < toB - kSlack)
    return refuse("Run B has no position for all of this part. Select a shorter part");

  const Stats x = segmentStats(a, from, to), y = segmentStats(b, fromB, toB);
  Comparison c;
  c.startA = from, c.startB = fromB, c.duration = duration;
  c.referenceDifference = match->residual;
  c.measures = {
      {"rmse_cm", "Tracking RMSE", "cm", Better::Lower, x.rmse, y.rmse},
      {"rmse_horizontal_cm", "Horizontal RMSE", "cm", Better::Lower, x.rmseXY, y.rmseXY},
      {"rmse_vertical_cm", "Vertical RMSE", "cm", Better::Lower, x.rmseZ, y.rmseZ},
      {"peak_cm", "Peak error", "cm", Better::Lower, x.peak, y.peak},
      {"solver_mean_ms", "Mean solver time", "ms", Better::Lower, x.solverMean, y.solverMean},
      {"solver_peak_ms", "Peak solver time", "ms", Better::Lower, x.solverPeak, y.solverPeak},
      // The configured rate is not known, so more is not better.
      {"controller_mean_hz", "Controller frequency", "Hz", Better::Neither, x.frequencyMean, y.frequencyMean}};
  c.errorA = errorFromStart(a, from, duration);
  c.errorB = errorFromStart(b, fromB, duration);
  return c;
}

}  // namespace fd
