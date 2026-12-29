// Publishes the simulated flight on real ROS 2 topics, to try FlightDeck without PX4.
// This is a separate program: FlightDeck itself never publishes.
#include <geometry_msgs/msg/vector3_stamped.hpp>
#include <nav_msgs/msg/path.hpp>
#include <px4_msgs/msg/battery_status.hpp>
#include <px4_msgs/msg/trajectory_setpoint.hpp>
#include <px4_msgs/msg/vehicle_odometry.hpp>
#include <px4_msgs/msg/vehicle_rates_setpoint.hpp>
#include <px4_msgs/msg/vehicle_status.hpp>
#include <rclcpp/rclcpp.hpp>
#include <std_msgs/msg/float64.hpp>
#include <visualization_msgs/msg/marker_array.hpp>

#include "demo.hpp"

using visualization_msgs::msg::Marker;
using visualization_msgs::msg::MarkerArray;

namespace {
nav_msgs::msg::Path toPath(const fd::Line& line) {
  nav_msgs::msg::Path path;  // empty frame_id: NED, as uavlib-ros2 publishes it
  for (const fd::Vec3& p : line) {
    auto& pose = path.poses.emplace_back().pose;
    pose.position.x = p.x;
    pose.position.y = p.y;
    pose.position.z = p.z;
  }
  return path;
}

// Markers use the ENU "map" frame, as RViz expects.
void toEnu(const fd::Vec3& p, geometry_msgs::msg::Point& out) { out.x = p.y; out.y = p.x; out.z = -p.z; }

struct Vehicle {
  fd::DemoVehicle demo;
  rclcpp::Publisher<px4_msgs::msg::VehicleOdometry>::SharedPtr odometry;
  rclcpp::Publisher<px4_msgs::msg::VehicleRatesSetpoint>::SharedPtr rates;
  rclcpp::Publisher<px4_msgs::msg::VehicleStatus>::SharedPtr status;
  rclcpp::Publisher<px4_msgs::msg::BatteryStatus>::SharedPtr battery;
  rclcpp::Publisher<px4_msgs::msg::TrajectorySetpoint>::SharedPtr reference;
  rclcpp::Publisher<nav_msgs::msg::Path>::SharedPtr referencePath, prediction;
  rclcpp::Publisher<MarkerArray>::SharedPtr samples;
  rclcpp::Publisher<std_msgs::msg::Float64>::SharedPtr solver;
  rclcpp::Publisher<geometry_msgs::msg::Vector3Stamped>::SharedPtr force;

  Vehicle(rclcpp::Node& node, const std::string& ns) {
    const auto px4 = rclcpp::QoS(10).best_effort().transient_local();
    odometry = node.create_publisher<px4_msgs::msg::VehicleOdometry>(ns + "/fmu/out/vehicle_odometry", px4);
    rates = node.create_publisher<px4_msgs::msg::VehicleRatesSetpoint>(ns + "/fmu/in/vehicle_rates_setpoint", px4);
    status = node.create_publisher<px4_msgs::msg::VehicleStatus>(ns + "/fmu/out/vehicle_status_v4", px4);
    battery = node.create_publisher<px4_msgs::msg::BatteryStatus>(ns + "/fmu/out/battery_status_v1", px4);
    const std::string controller = ns + "/position_controller/";
    reference = node.create_publisher<px4_msgs::msg::TrajectorySetpoint>(controller + "reference", 10);
    referencePath = node.create_publisher<nav_msgs::msg::Path>(controller + "trajectory", 10);
    prediction = node.create_publisher<nav_msgs::msg::Path>(controller + "prediction", 10);
    samples = node.create_publisher<MarkerArray>(controller + "samples", 10);
    solver = node.create_publisher<std_msgs::msg::Float64>(controller + "solve_time_ms", 10);
    force = node.create_publisher<geometry_msgs::msg::Vector3Stamped>(ns + "/wrench_observer/external_force", 10);
  }

  void publish(long tick, rclcpp::Time stamp) {
    const bool withPaths = tick % 5 == 0;
    const fd::DemoFrame f = demo.frame(double(tick) / fd::kDemoRate, withPaths);
    const uint64_t us = uint64_t(stamp.nanoseconds() / 1000);

    px4_msgs::msg::VehicleOdometry o;
    o.timestamp = o.timestamp_sample = us;
    o.pose_frame = o.POSE_FRAME_NED;
    o.velocity_frame = o.VELOCITY_FRAME_NED;
    const auto &p = f.odometry.position, &v = f.odometry.velocity, &w = f.attitude.rates;
    o.position = {p.x, p.y, p.z};
    o.velocity = {v.x, v.y, v.z};
    o.angular_velocity = {w.x, w.y, w.z};
    o.q = f.attitude.q;
    odometry->publish(o);

    px4_msgs::msg::TrajectorySetpoint r;
    r.timestamp = us;
    r.position = {f.reference.x, f.reference.y, f.reference.z};
    reference->publish(r);

    geometry_msgs::msg::Vector3Stamped e;
    e.header.stamp = stamp;
    e.vector.x = f.force.x;
    e.vector.y = f.force.y;
    e.vector.z = f.force.z;
    force->publish(e);

    if (f.commandSent) {
      px4_msgs::msg::VehicleRatesSetpoint c;
      c.timestamp = us;
      c.roll = f.command.rates.x;
      c.pitch = f.command.rates.y;
      c.yaw = f.command.rates.z;
      c.thrust_body = {0, 0, -f.command.thrust};
      rates->publish(c);
      std_msgs::msg::Float64 ms;
      ms.data = f.solverMs;
      solver->publish(ms);
    }
    if (withPaths) {
      referencePath->publish(toPath(f.referencePath));
      prediction->publish(toPath(f.prediction));
      MarkerArray lines;
      for (const fd::Line& line : f.samples) {
        Marker m;
        m.header.frame_id = "map";
        m.header.stamp = stamp;
        m.id = int(lines.markers.size());
        m.type = Marker::LINE_STRIP;
        m.scale.x = 0.01;
        m.color.a = m.color.r = m.color.b = 1;
        for (const fd::Vec3& q : line) toEnu(q, m.points.emplace_back());
        lines.markers.push_back(std::move(m));
      }
      samples->publish(lines);
    }
    if (tick % 50 == 0) {
      px4_msgs::msg::VehicleStatus s;
      s.timestamp = us;
      s.arming_state = s.ARMING_STATE_ARMED;
      s.nav_state = s.NAVIGATION_STATE_OFFBOARD;
      status->publish(s);
      px4_msgs::msg::BatteryStatus b;
      b.timestamp = us;
      b.connected = true;
      b.remaining = 0.84f;
      battery->publish(b);
    }
  }
};
}  // namespace

int main(int argc, char** argv) {
  rclcpp::init(argc, argv);
  auto node = std::make_shared<rclcpp::Node>("flightdeck_demo_publisher");
  const long count = node->declare_parameter("vehicles", 1);
  const double errorScale = node->declare_parameter("error_scale", 1.0);
  std::vector<Vehicle> vehicles;
  for (long i = 0; i < count; ++i) {
    vehicles.emplace_back(*node, count == 1 ? "" : "/px4_" + std::to_string(i + 1));
    vehicles.back().demo.errorScale = errorScale;
    vehicles.back().demo.phase = double(i) * 6;
  }

  const auto latched = rclcpp::QoS(1).reliable().transient_local();
  auto waypoints = node->create_publisher<nav_msgs::msg::Path>("/waypoints", latched);
  auto obstacles = node->create_publisher<MarkerArray>("/obstacles", latched);
  waypoints->publish(toPath(fd::demoWaypoints()));
  MarkerArray markers;
  for (const fd::Obstacle& o : fd::demoObstacles()) {
    Marker m;
    m.header.frame_id = "map";
    m.id = int(markers.markers.size());
    m.type = o.shape == fd::Obstacle::Box ? Marker::CUBE
             : o.shape == fd::Obstacle::Sphere ? Marker::SPHERE : Marker::CYLINDER;
    toEnu(o.position, m.pose.position);
    m.pose.orientation.z = std::sin(-o.yawDeg / fd::kRadToDeg / 2);
    m.pose.orientation.w = std::cos(-o.yawDeg / fd::kRadToDeg / 2);
    m.scale.x = o.size.y;
    m.scale.y = o.size.x;
    m.scale.z = o.size.z;
    m.color.a = m.color.r = 1;
    markers.markers.push_back(m);
  }
  obstacles->publish(markers);

  long tick = 0;
  auto timer = node->create_wall_timer(std::chrono::duration<double>(1 / fd::kDemoRate), [&] {
    for (Vehicle& v : vehicles) v.publish(tick, node->now());
    ++tick;
  });
  rclcpp::spin(node);
  rclcpp::shutdown();
}
