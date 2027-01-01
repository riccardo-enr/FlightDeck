// End to end over real DDS: a separate process publishes, the listener records, the bag replays.
#include <signal.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <filesystem>
#include <thread>

#include <geometry_msgs/msg/vector3.hpp>
#include <rclcpp/rclcpp.hpp>
#include <rclcpp/serialization.hpp>
#include <sensor_msgs/point_cloud2_iterator.hpp>
#include <visualization_msgs/msg/marker_array.hpp>

#include "analysis.hpp"
#include "check.hpp"
#include "recording.hpp"
#include "ros_io.hpp"

using namespace fd;
using namespace std::chrono_literals;

// A map in ENU must land in NED with its cell size, and a damaged one must be refused.
void testMap() {
  const auto send = [](const sensor_msgs::msg::PointCloud2& cloud, Dataset& data) {
    auto bytes = std::make_shared<rclcpp::SerializedMessage>();
    rclcpp::Serialization<sensor_msgs::msg::PointCloud2>().serialize_message(&cloud, bytes.get());
    return apply({{Role::Map, "", 0}, 1.0, bytes}, data);
  };
  sensor_msgs::msg::PointCloud2 cloud;
  cloud.header.frame_id = "map";
  sensor_msgs::PointCloud2Modifier(cloud).setPointCloud2FieldsByString(1, "xyz");
  sensor_msgs::PointCloud2Modifier(cloud).resize(2);
  sensor_msgs::PointCloud2Iterator<float> x(cloud, "x");
  x[0] = 1, x[1] = 2, x[2] = 3;
  ++x;
  x[0] = 1, x[1] = 2.2f, x[2] = 3;
  Dataset data;
  CHECK(send(cloud, data) && data.map.v[0].cells.size() == 2);
  CHECK(near(data.map.v[0].cells[0].x, 2, 1e-6) && near(data.map.v[0].cells[0].y, 1, 1e-6));
  CHECK(near(data.map.v[0].cells[0].z, -3, 1e-6) && near(data.map.v[0].size, 0.2, 1e-5));
  cloud.fields.pop_back();
  CHECK(!send(cloud, data));
}

// Gazebo's wind force is ENU, the HOSM estimate it is drawn over is NED.
void testTrueForce() {
  geometry_msgs::msg::Vector3 enu;
  enu.x = 1, enu.y = 2, enu.z = 3;
  auto bytes = std::make_shared<rclcpp::SerializedMessage>();
  rclcpp::Serialization<geometry_msgs::msg::Vector3>().serialize_message(&enu, bytes.get());
  Dataset data;
  CHECK(apply({{Role::TrueForce, "", 0}, 1.0, bytes}, data) && apply({{Role::Wind, "", 0}, 1.0, bytes}, data));
  const Vehicle& v = data.vehicles.at("");
  CHECK(v.wind.v.at(0).x == 2 && v.wind.v[0].y == 1 && v.wind.v[0].z == -3);
  const auto at = [&](Signal s) { return v.setpointCurve(s, 0, 2).v.at(0); };
  CHECK(near(at(Signal::ForceX), 2, 1e-6) && near(at(Signal::ForceY), 1, 1e-6) && near(at(Signal::ForceZ), -3, 1e-6));
}

// An ENU ellipsoid turned 90 degrees about up keeps its long axis where it points, in NED.
void testCovariance() {
  visualization_msgs::msg::MarkerArray array;
  auto& m = array.markers.emplace_back();
  m.header.frame_id = "map", m.ns = "cc_steered", m.type = m.SPHERE;
  m.pose.position.x = 1, m.pose.position.y = 2, m.pose.position.z = 3;
  m.pose.orientation.w = m.pose.orientation.z = std::sqrt(0.5);
  m.scale.x = 4, m.scale.y = m.scale.z = 2;
  auto bytes = std::make_shared<rclcpp::SerializedMessage>();
  rclcpp::Serialization<visualization_msgs::msg::MarkerArray>().serialize_message(&array, bytes.get());
  Dataset data;
  CHECK(apply({{Role::Covariance, "", 0}, 1.0, bytes}, data));
  const Ellipsoid e = data.vehicles.at("").covariance.v.at(0).at(0);
  CHECK(e.steered && near(e.centre.x, 2, 1e-6) && near(e.centre.z, -3, 1e-6));
  CHECK(near(e.axes[0].x, 2, 1e-5) && near(e.axes[0].y, 0, 1e-5));  // east turned to north
}

int main(int argc, char** argv) {
  testMap();
  testCovariance();
  testTrueForce();
  CHECK(argc == 2);
  const pid_t publisher = fork();
  if (publisher == 0) {
    prctl(PR_SET_PDEATHSIG, SIGKILL);  // do not outlive a failed test
    execl(argv[1], argv[1], "--ros-args", "-p", "vehicles:=2", nullptr);
    _exit(127);
  }
  const auto bag = std::filesystem::temp_directory_path() / ("flightdeck_test_" + std::to_string(getpid()));
  Dataset live;
  const auto pump = [&](RosListener& listener, std::chrono::milliseconds time) {
    for (const auto end = std::chrono::steady_clock::now() + time; std::chrono::steady_clock::now() < end;) {
      for (const auto& m : listener.drain()) CHECK(apply(m, live));
      std::this_thread::sleep_for(10ms);
    }
  };
  {
    RosListener listener{Topics{}};
    pump(listener, 4s);
    CHECK(listener.startRecording(bag).empty());
    pump(listener, 5s);

    // FlightDeck must be a pure listener.
    rclcpp::init(0, nullptr);
    auto observer = std::make_shared<rclcpp::Node>("observer");
    std::this_thread::sleep_for(1s);
    CHECK(observer->count_subscribers("/px4_1/fmu/out/vehicle_odometry") == 1);
    for (const auto& [topic, types] : observer->get_topic_names_and_types())
      for (const auto& p : observer->get_publishers_info_by_topic(topic))
        CHECK(p.node_name() != "flightdeck");
    CHECK(observer->get_service_names_and_types_by_node("flightdeck", "/").empty());
    rclcpp::shutdown();
    CHECK(listener.stopRecording().empty());
  }
  kill(publisher, SIGINT);
  int status = 0;
  waitpid(publisher, &status, 0);
  CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);

  OpenOptions options;
  options.bag = [](const std::string& path) { return loadBag(path, Topics{}); };
  const Opened opened = openRecording(bag, options);
  for (const std::string& w : opened.warnings) std::fprintf(stderr, "%s\n", w.c_str());
  const auto replay = opened.run;
  CHECK(replay && opened.error.empty() && opened.warnings.empty());
  // Only what is asked for is read, and it is the same as in the whole.
  const auto part = loadBag(bag, Topics{}, {Role::Odometry}).run;
  CHECK(part && part->obstacles.empty() && part->waypoints.empty());
  for (const auto& [name, v] : part->vehicles) {
    CHECK(v.odometry.t == replay->vehicles.at(name).odometry.t && v.odometry.size() > 100);
    CHECK(v.status.empty() && v.reference.empty() && v.prediction.empty() && v.battery.empty());
  }
  for (const Dataset* d : {static_cast<const Dataset*>(&live), static_cast<const Dataset*>(replay.get())}) {
    CHECK(d->flying() == (std::vector<std::string>{"/px4_1", "/px4_2"}));
    CHECK(!d->obstacles.empty() && d->obstacles.v.back().size() == 3);
    CHECK(near(d->obstacles.v.back()[0].position.x, 3.2, 1e-4));  // back from ENU
    CHECK(near(d->obstacles.v.back()[0].yawDeg, 20, 1e-3));
    CHECK(d->waypoints.v.back().size() == 8);
    for (const auto& [name, v] : d->vehicles) {
      const double t = v.end() - 0.5;
      CHECK(v.status.v.back().mode == "OFFBOARD" && v.status.v.back().armed);
      CHECK(near(v.battery.v.back(), 0.84, 1e-3));
      CHECK(near(v.frequencyAt(t), 100, 15));
      CHECK(v.value(Signal::SolverTime, t) > 4 && !std::isnan(v.value(Signal::ForceX, t)));
      CHECK(v.prediction.at(t)->size() == 26 && v.samples.at(t)->size() == 24);
      // Samples arrive in ENU and must land on the NED prediction they fan out from.
      CHECK(((*v.samples.at(t))[0][0] - (*v.prediction.at(t))[0]).norm() < 0.6);
      CHECK(segmentStats(v, v.start(), v.end()).rmse < 100);
    }
  }
  // What a power cut leaves behind: no metadata, and a file that stops part way.
  std::filesystem::remove(bag / "metadata.yaml");
  for (const auto& entry : std::filesystem::directory_iterator(bag))
    std::filesystem::resize_file(entry.path(), std::filesystem::file_size(entry.path()) * 2 / 3);
  const Opened half = openRecording(bag, options);
  const auto cut = half.run;
  CHECK(!half.warnings.empty() && half.warnings[0] == kCutShort);
  CHECK(cut && cut->end() - cut->start() > 1);
  std::filesystem::remove_all(bag);
  std::puts("ok");
}
