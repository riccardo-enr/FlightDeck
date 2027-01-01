// Opens recorded flights. The format is decided by what a file contains, never by its name.
#pragma once

#include <functional>
#include <optional>

#include "dataset.hpp"
#include "ulog.hpp"

namespace fd {

struct OpenOptions {
  std::optional<Lemniscate> lemniscate;              // reference to rebuild for PX4 logs without one
  std::function<Opened(const std::string&)> bag;     // reads ROS 2 bags; empty in a build without ROS 2
};

// Opens a PX4 .ulg, a MAVLink .tlog, an .mcap file or a rosbag2 folder. Never throws.
Opened openRecording(const std::string& path, const OpenOptions& options = {});

}  // namespace fd
