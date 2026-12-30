// Reads PX4 .ulg flight logs. Format: https://docs.px4.io/main/en/dev_log/ulog_file_format
#pragma once

#include <memory>
#include <string>

#include "dataset.hpp"

namespace fd {

// The figure-eight that uavlib-ros2 flies. Its reference stays in ROS, so a PX4 log never has it.
struct Lemniscate {
  double amplitude = 4, omega = 0.35, height = 2;  // m, rad/s, m
  double startHeight = 1.8;                        // m; the figure starts on climbing through this
  Vec3 at(double t) const;
};

// Adds the reference from the start height until offboard mode ends. False if it never started.
bool addLemniscate(Vehicle& vehicle, const Lemniscate& shape);

// Times are on the autopilot's clock, usually seconds since it started.
std::shared_ptr<Dataset> loadUlog(const std::string& path, std::string& error);

}  // namespace fd
