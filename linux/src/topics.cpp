#include "topics.hpp"

#include <algorithm>
#include <cctype>

namespace fd {

Topics::Topics()
    : specs{{
          {"odometry", "/fmu/out/vehicle_odometry", "px4_msgs/msg/VehicleOdometry", true},
          {"rates", "/fmu/in/vehicle_rates_setpoint", "px4_msgs/msg/VehicleRatesSetpoint", true},
          {"acceleration", "/fmu/in/trajectory_setpoint", "px4_msgs/msg/TrajectorySetpoint", true},
          {"status", "/fmu/out/vehicle_status", "px4_msgs/msg/VehicleStatus", true},
          {"battery", "/fmu/out/battery_status", "px4_msgs/msg/BatteryStatus", true},
          {"gps", "/fmu/out/vehicle_gps_position", "px4_msgs/msg/SensorGps", true},
          {"estimator", "/fmu/out/estimator_status_flags", "px4_msgs/msg/EstimatorStatusFlags", true},
          {"timesync", "/fmu/out/timesync_status", "px4_msgs/msg/TimesyncStatus", true},
          {"reference", "/position_controller/reference", "px4_msgs/msg/TrajectorySetpoint"},
          {"reference_path", "/position_controller/trajectory", "nav_msgs/msg/Path"},
          {"prediction", "/position_controller/prediction", "nav_msgs/msg/Path"},
          {"samples", "/position_controller/samples", "visualization_msgs/msg/MarkerArray"},
          {"solver_time", "/position_controller/solve_time_ms", "std_msgs/msg/Float64"},
          {"force", "/wrench_observer/external_force", "geometry_msgs/msg/Vector3Stamped"},
          {"obstacles", "/obstacles", "visualization_msgs/msg/MarkerArray", false, true},
          {"waypoints", "/waypoints", "nav_msgs/msg/Path", false, true},
          // Topics without a name here have no common one, so a project's config must give it.
          {"map", "", "sensor_msgs/msg/PointCloud2", false, true},
          {"coverage", "", "std_msgs/msg/Float32", false, true},
          {"true_force", "", "geometry_msgs/msg/Vector3"},
          {"covariance", "/position_mppi/cc_viz", "visualization_msgs/msg/MarkerArray"},
          {"wind", "", "geometry_msgs/msg/Vector3"},
          {"plan", "", ""},
      }} {}

std::optional<TopicMatch> Topics::match(const std::string& topic, const std::string& type) const {
  std::string plain = topic;
  int version = 0;
  if (const size_t at = topic.rfind("_v"); at != std::string::npos && at + 2 < topic.size() &&
                                           topic.size() - at <= 6 &&
                                           std::all_of(topic.begin() + long(at) + 2, topic.end(),
                                                       [](unsigned char c) { return std::isdigit(c); })) {
    plain = topic.substr(0, at);
    version = std::stoi(topic.substr(at + 2));
  }
  for (int i = 0; i < kRoleCount; ++i) {
    const TopicSpec& spec = specs[size_t(i)];
    if (spec.name.empty() || (!spec.type.empty() && spec.type != type)) continue;
    const auto endsWith = [&](const std::string& s) {
      return s.size() >= spec.name.size() &&
             s.compare(s.size() - spec.name.size(), spec.name.size(), spec.name) == 0;
    };
    if (spec.global) {
      if (topic == spec.name) return TopicMatch{Role(i), "", 0};
    } else if (endsWith(topic)) {
      return TopicMatch{Role(i), topic.substr(0, topic.size() - spec.name.size()), 0};
    } else if (spec.px4 && endsWith(plain)) {
      return TopicMatch{Role(i), plain.substr(0, plain.size() - spec.name.size()), version};
    }
  }
  return {};
}

bool Topics::rename(const std::string& key, const std::string& name) {
  for (TopicSpec& spec : specs)
    if (spec.key == key) {
      spec.name = name.empty() || name[0] == '/' ? name : "/" + name;
      return true;
    }
  return false;
}

}  // namespace fd
