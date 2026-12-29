// Simulated flight for trying the app without a vehicle.
#pragma once

#include "dataset.hpp"

namespace fd {

struct DemoFrame {
  Odometry odometry;
  Attitude attitude;
  Vec3 reference, force;
  Command command;
  float solverMs = 0;
  bool commandSent = true;  // false on ticks where a slow solve missed its deadline
  Line referencePath, prediction;
  std::vector<Line> samples;
};

struct DemoVehicle {
  double phase = 0;       // s along the reference
  Vec3 origin;            // m
  double errorScale = 1;  // larger tracks worse
  // Every 20 s the solver slows down, and the vehicle overshoots shortly after.
  Vec3 referenceAt(double t) const;
  Vec3 positionAt(double t) const;
  DemoFrame frame(double t, bool withPaths) const;
};

constexpr double kDemoRate = 100;  // Hz
Line demoWaypoints();
std::vector<Obstacle> demoObstacles();
// Appends tick number `tick` of a demo flight that began at `epoch`.
void addDemoTick(Dataset& data, const std::string& name, const DemoVehicle& vehicle,
                 double epoch, long tick);

}  // namespace fd
