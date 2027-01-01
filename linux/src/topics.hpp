// Which ROS topics FlightDeck reads and what each one means.
#pragma once

#include <array>
#include <optional>
#include <string>

namespace fd {

enum class Role {
  Odometry, Rates, Acceleration, Status, Battery, Gps, Estimator, Timesync,
  Reference, ReferencePath, Prediction, Samples, SolverTime, Force, Obstacles, Waypoints,
  Map, Coverage, TrueForce, Covariance, Wind, Plan
};
constexpr int kRoleCount = 22;

struct TopicSpec {
  std::string key;   // name in the config file
  std::string name;  // relative to the vehicle namespace
  std::string type;  // empty: any, for topics that are only counted
  bool px4 = false;     // may carry a message version suffix such as _v4
  bool global = false;  // shared by all vehicles, so not namespaced
};

struct TopicMatch {
  Role role;
  std::string vehicle;  // "" or "/px4_1"
  int version = 0;
};

struct Topics {
  std::array<TopicSpec, kRoleCount> specs;
  Topics();
  std::optional<TopicMatch> match(const std::string& topic, const std::string& type) const;
  bool rename(const std::string& key, const std::string& name);  // false for an unknown key
};

}  // namespace fd
