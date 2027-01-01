// The ROS 2 bag reader to plug into openRecording, or none in a build without ROS 2.
#pragma once

#include <set>

#include "recording.hpp"
#include "topics.hpp"
#ifdef FLIGHTDECK_ROS
#include "ros_io.hpp"
#endif

namespace fd {

// Reads only the given kinds of data, or all of them when none is given.
inline std::function<Opened(const std::string&)> bagReader([[maybe_unused]] const Topics& topics,
                                                           [[maybe_unused]] const std::set<Role>& wanted = {}) {
#ifdef FLIGHTDECK_ROS
  return [topics, wanted](const std::string& path) { return loadBag(path, topics, wanted); };
#else
  return {};
#endif
}

}  // namespace fd
