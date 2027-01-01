// How two runs did on the same reference.
#pragma once

#include "analysis.hpp"

namespace fd {

enum class Better { Lower = -1, Neither = 0, Higher = 1 };

struct Measure {
  const char* key;  // for programs, with the unit
  const char* name;
  const char* unit;
  Better better;
  double a = kNaN, b = kNaN;
};

struct Comparison {
  std::string error;  // why the runs cannot be compared, and then nothing else is set
  // The matched part: where both runs follow the same reference.
  double startA = 0, startB = 0, duration = 0;  // s
  double referenceDifference = 0;               // mean distance between the two references, m
  std::vector<Measure> measures;
  Curve errorA, errorB;  // tracking error, cm, from the start of the matched part
};

// The part of run A to compare. One the user selected is only ever trimmed to the reference. Any other
// moves as a whole to where the reference begins, because a recording opens before takeoff.
struct Wanted { double from, to; bool selected; };

Comparison compareTracking(const Vehicle& a, Wanted wanted, const Vehicle& b);

}  // namespace fd
