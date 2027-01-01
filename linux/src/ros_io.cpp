#include "ros_io.hpp"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

#include <geometry_msgs/msg/vector3.hpp>
#include <geometry_msgs/msg/vector3_stamped.hpp>
#include <nav_msgs/msg/path.hpp>
#include <px4_msgs/msg/battery_status.hpp>
#include <px4_msgs/msg/estimator_status_flags.hpp>
#include <px4_msgs/msg/sensor_gps.hpp>
#include <px4_msgs/msg/timesync_status.hpp>
#include <px4_msgs/msg/trajectory_setpoint.hpp>
#include <px4_msgs/msg/vehicle_odometry.hpp>
#include <px4_msgs/msg/vehicle_rates_setpoint.hpp>
#include <px4_msgs/msg/vehicle_status.hpp>
#include <rclcpp/rclcpp.hpp>
#include <rclcpp/serialization.hpp>
#include <rosbag2_cpp/reader.hpp>
#include <rosbag2_cpp/writer.hpp>
#include <std_msgs/msg/float64.hpp>
#include <sensor_msgs/msg/point_cloud2.hpp>
#include <std_msgs/msg/float32.hpp>
#include <visualization_msgs/msg/marker_array.hpp>

namespace fd {

namespace {
template <class M>
M decode(const RosMessage& m) {
  M message;
  rclcpp::Serialization<M>().deserialize_message(m.data.get(), &message);
  return message;
}

Vec3 vec(const std::array<float, 3>& a) { return {a[0], a[1], a[2]}; }
Vec3 vec(double x, double y, double z) { return {float(x), float(y), float(z)}; }

// The controllers leave frame_id empty for NED. Any other name is a normal ROS ENU frame.
bool isNed(const std::string& frame) {
  return frame.empty() || frame.find("ned") != std::string::npos ||
         frame.find("NED") != std::string::npos;
}
Vec3 toNed(Vec3 p, bool ned) { return ned ? p : Vec3{p.y, p.x, -p.z}; }

Line decodePath(const RosMessage& m) {
  const auto path = decode<nav_msgs::msg::Path>(m);
  const bool ned = isNed(path.header.frame_id);
  Line line;
  for (const auto& pose : path.poses) {
    const auto& p = pose.pose.position;
    line.push_back(toNed(vec(p.x, p.y, p.z), ned));
  }
  return line;
}

using Marker = visualization_msgs::msg::Marker;

// Position of a marker-frame point, in NED.
Vec3 place(const Marker& m, double x, double y, double z) {
  const auto& q = m.pose.orientation;
  const auto& o = m.pose.position;
  const double n = q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z;
  if (n > 0.5) {  // an all-zero quaternion means "unset"
    const double tx = 2 * (q.y * z - q.z * y), ty = 2 * (q.z * x - q.x * z),
                 tz = 2 * (q.x * y - q.y * x);
    const double rx = x + q.w * tx + q.y * tz - q.z * ty, ry = y + q.w * ty + q.z * tx - q.x * tz,
                 rz = z + q.w * tz + q.x * ty - q.y * tx;
    x = rx, y = ry, z = rz;
  }
  return toNed(vec(x + o.x, y + o.y, z + o.z), isNed(m.header.frame_id));
}

std::vector<Line> decodeSamples(const RosMessage& message) {
  std::vector<Line> lines;
  for (const Marker& m : decode<visualization_msgs::msg::MarkerArray>(message).markers) {
    if (m.action != Marker::ADD) continue;
    if (m.type == Marker::LINE_STRIP) {
      Line line;
      for (const auto& p : m.points) line.push_back(place(m, p.x, p.y, p.z));
      lines.push_back(std::move(line));
    } else if (m.type == Marker::LINE_LIST) {
      for (size_t i = 0; i + 1 < m.points.size(); i += 2) {
        const auto &a = m.points[i], &b = m.points[i + 1];
        lines.push_back({place(m, a.x, a.y, a.z), place(m, b.x, b.y, b.z)});
      }
    }
  }
  return lines;
}

std::vector<Ellipsoid> decodeCovariance(const RosMessage& message) {
  std::vector<Ellipsoid> list;
  for (const Marker& m : decode<visualization_msgs::msg::MarkerArray>(message).markers) {
    if (m.action != Marker::ADD || m.type != Marker::SPHERE) continue;
    const Vec3 c = place(m, 0, 0, 0);
    list.push_back({c,
                    {place(m, m.scale.x / 2, 0, 0) - c, place(m, 0, m.scale.y / 2, 0) - c,
                     place(m, 0, 0, m.scale.z / 2) - c},
                    m.ns.find("steered") != std::string::npos});
  }
  return list;
}

void applyObstacles(const RosMessage& message, Dataset& data) {
  auto& known = data.obstacleById;
  for (const Marker& m : decode<visualization_msgs::msg::MarkerArray>(message).markers) {
    const std::string id = m.ns + "/" + std::to_string(m.id);
    if (m.action == Marker::DELETEALL) known.clear();
    if (m.action == Marker::DELETE) known.erase(id);
    if (m.action != Marker::ADD) continue;
    Obstacle o;
    if (m.type == Marker::SPHERE) o.shape = Obstacle::Sphere;
    else if (m.type == Marker::CYLINDER) o.shape = Obstacle::Cylinder;
    else if (m.type != Marker::CUBE) continue;
    const bool ned = isNed(m.header.frame_id);
    o.position = place(m, 0, 0, 0);
    o.size = ned ? vec(m.scale.x, m.scale.y, m.scale.z) : vec(m.scale.y, m.scale.x, m.scale.z);
    const auto& q = m.pose.orientation;
    const double yaw = std::atan2(2 * (q.w * q.z + q.x * q.y), 1 - 2 * (q.y * q.y + q.z * q.z));
    o.yawDeg = float((ned ? yaw : -yaw) * kRadToDeg);
    known[id] = o;
  }
  std::vector<Obstacle> all;
  for (const auto& [id, o] : known) all.push_back(o);
  data.obstacles.add(message.t, std::move(all));
}

// Cells have no size in the message. The smallest step between their coordinates is it.
float cellSize(const Line& cells) {
  std::vector<float> x;
  for (const Vec3& p : cells) x.push_back(p.x);
  std::sort(x.begin(), x.end());
  float size = std::numeric_limits<float>::infinity();
  for (size_t i = 1; i < x.size(); ++i)
    if (x[i] - x[i - 1] > 0.01f) size = std::min(size, x[i] - x[i - 1]);
  return std::isfinite(size) ? size : 0.1f;
}

MapCells decodeMap(const RosMessage& message) {
  const auto cloud = decode<sensor_msgs::msg::PointCloud2>(message);
  size_t offset[3];
  for (int k = 0; k < 3; ++k) {
    const auto field = std::find_if(cloud.fields.begin(), cloud.fields.end(),
                                    [&](const auto& f) { return f.name == std::string(1, char('x' + k)); });
    if (field == cloud.fields.end() || field->datatype != sensor_msgs::msg::PointField::FLOAT32 ||
        field->offset + sizeof(float) > cloud.point_step)
      throw std::runtime_error("a map needs x, y and z as 32-bit floats");
    offset[k] = field->offset;
  }
  if (cloud.is_bigendian) throw std::runtime_error("big-endian maps are not supported");
  const bool ned = isNed(cloud.header.frame_id);
  MapCells map;
  for (size_t at = 0; at + cloud.point_step <= cloud.data.size(); at += cloud.point_step) {
    float p[3];
    for (int k = 0; k < 3; ++k) std::memcpy(&p[k], &cloud.data[at + offset[k]], sizeof(float));
    if (const Vec3 cell = toNed(vec(p[0], p[1], p[2]), ned); cell.finite()) map.cells.push_back(cell);
  }
  map.size = cellSize(map.cells);
  return map;
}

// PX4 1.18 dropped the reject_* fields, so they only count when the message has them.
template <class Flags>
bool healthy(const Flags& f) {
  bool rejecting = false;
  if constexpr (requires { f.reject_hor_vel; })
    rejecting = f.reject_hor_vel || f.reject_ver_vel || f.reject_hor_pos || f.reject_ver_pos || f.reject_yaw;
  return f.cs_tilt_align && f.cs_yaw_align && !f.cs_inertial_dead_reckoning &&
         !f.fs_bad_acc_vertical && !f.fs_bad_acc_clipping && !rejecting;
}

void applyUnchecked(const RosMessage& m, Dataset& data) {
  using namespace px4_msgs::msg;
  if (m.topic.role == Role::Obstacles) return applyObstacles(m, data);
  if (m.topic.role == Role::Waypoints) {
    data.waypoints.add(m.t, decodePath(m));
    return;
  }
  if (m.topic.role == Role::Map) {
    data.map.add(m.t, decodeMap(m), 0.45);
    return;
  }
  if (m.topic.role == Role::Coverage) {
    data.coverage.add(m.t, decode<std_msgs::msg::Float32>(m).data);
    return;
  }
  Vehicle& v = data.vehicles[m.topic.vehicle];
  switch (m.topic.role) {
    case Role::Odometry: {
      const auto o = decode<VehicleOdometry>(m);
      if (std::isfinite(o.q[0])) v.attitude.add(m.t, {o.q, vec(o.angular_velocity)});
      if (vec(o.position).finite()) v.odometry.add(m.t, {vec(o.position), vec(o.velocity)});
      break;
    }
    case Role::Rates: {
      const auto r = decode<VehicleRatesSetpoint>(m);
      v.command.add(m.t, {{r.roll, r.pitch, r.yaw}, -r.thrust_body[2]});
      break;
    }
    case Role::Acceleration: v.accelerationCommand.add(m.t, 1); break;
    case Role::Plan: v.plan.add(m.t, 1); break;
    case Role::Status: {
      const auto s = decode<VehicleStatus>(m);
      v.status.add(m.t, {s.arming_state == VehicleStatus::ARMING_STATE_ARMED, px4ModeName(s.nav_state)});
      break;
    }
    case Role::Battery:
      if (const auto b = decode<BatteryStatus>(m); b.connected && b.remaining >= 0)
        v.battery.add(m.t, b.remaining);
      break;
    case Role::Gps: {
      const auto g = decode<SensorGps>(m);
      v.gps.add(m.t, {g.fix_type, g.satellites_used});
      break;
    }
    case Role::Estimator: v.estimatorOk.add(m.t, healthy(decode<EstimatorStatusFlags>(m))); break;
    case Role::Timesync:
      v.roundTripMs.add(m.t, float(decode<TimesyncStatus>(m).round_trip_time) / 1000);
      break;
    case Role::Reference:
      if (const Vec3 p = vec(decode<TrajectorySetpoint>(m).position); p.finite())
        v.reference.add(m.t, p);
      break;
    // Paths are only drawn, so ten a second is plenty and keeps long flights small.
    case Role::ReferencePath: v.referencePath.add(m.t, decodePath(m), 0.09); break;
    case Role::Prediction: v.prediction.add(m.t, decodePath(m), 0.04); break;
    case Role::Samples:
      if (v.samples.empty() || m.t - v.samples.t.back() >= 0.09)
        v.samples.add(m.t, decodeSamples(m));
      break;
    case Role::Covariance: v.covariance.add(m.t, decodeCovariance(m), 0.04); break;
    case Role::SolverTime: v.solverMs.add(m.t, float(decode<std_msgs::msg::Float64>(m).data)); break;
    case Role::Force: {
      const auto f = decode<geometry_msgs::msg::Vector3Stamped>(m).vector;
      v.force.add(m.t, vec(f.x, f.y, f.z));
      break;
    }
    // Bridged from Gazebo, which works in ENU. The messages have no frame to say so.
    case Role::TrueForce:
    case Role::Wind: {
      const auto f = decode<geometry_msgs::msg::Vector3>(m);
      (m.topic.role == Role::Wind ? v.wind : v.trueForce).add(m.t, toNed(vec(f.x, f.y, f.z), false), 0.009);
      break;
    }
    default: break;
  }
}
}  // namespace

bool apply(const RosMessage& message, Dataset& data) {
  try {
    applyUnchecked(message, data);
    return true;
  } catch (const std::exception&) {
    return false;
  }
}

struct RosListener::Impl {
  struct Subscription {
    rclcpp::GenericSubscription::SharedPtr handle;
    rosbag2_storage::TopicMetadata metadata;
    TopicMatch topic;
    std::shared_ptr<const rclcpp::SerializedMessage> latched;  // kept so recordings include it
  };

  Topics topics;
  rclcpp::Context::SharedPtr context = std::make_shared<rclcpp::Context>();
  rclcpp::Node::SharedPtr node;
  std::unique_ptr<rclcpp::executors::SingleThreadedExecutor> executor;
  std::thread thread;
  std::atomic<bool> stop{false};
  std::mutex mutex;  // guards everything below
  std::vector<RosMessage> queue;
  std::map<std::string, Subscription> subscriptions;
  std::unique_ptr<rosbag2_cpp::Writer> writer;
  std::string writeError;

  Impl(const Topics& t, int domain) : topics(t) {
    rclcpp::InitOptions init;
    if (domain >= 0) init.set_domain_id(size_t(domain));
    context->init(0, nullptr, init);
    node = std::make_shared<rclcpp::Node>(
        "flightdeck", rclcpp::NodeOptions().context(context).enable_rosout(false)
            .start_parameter_services(false).start_parameter_event_publisher(false)
            .use_global_arguments(false)
            .parameter_overrides({{"start_type_description_service", false}}));
    rclcpp::ExecutorOptions options;
    options.context = context;
    executor = std::make_unique<rclcpp::executors::SingleThreadedExecutor>(options);
    executor->add_node(node);
    thread = std::thread([this] {
      auto nextScan = std::chrono::steady_clock::now();
      while (!stop && context->is_valid()) {
        if (std::chrono::steady_clock::now() >= nextScan) {
          scan();
          nextScan = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
        }
        executor->spin_once(std::chrono::milliseconds(50));
      }
    });
  }

  ~Impl() {
    stop = true;
    thread.join();
    subscriptions.clear();
    executor.reset();
    node.reset();
    context->shutdown("closing");
  }

  void scan() {
    for (const auto& [name, types] : node->get_topic_names_and_types()) {
      if (types.size() != 1) continue;
      const auto match = topics.match(name, types[0]);
      if (!match) continue;
      const auto publishers = node->get_publishers_info_by_topic(name);
      if (publishers.empty()) continue;
      std::lock_guard lock(mutex);
      // PX4 may offer several versions of a topic. Keep the newest.
      bool taken = false;
      for (auto it = subscriptions.begin(); it != subscriptions.end();) {
        const TopicMatch& other = it->second.topic;
        const bool same = other.role == match->role && other.vehicle == match->vehicle;
        if (same && other.version < match->version) it = subscriptions.erase(it);
        else taken |= same, ++it;
      }
      if (!taken) subscribe(name, types[0], *match, publishers);
    }
  }

  void subscribe(const std::string& name, const std::string& type, const TopicMatch& match,
                 const std::vector<rclcpp::TopicEndpointInfo>& publishers) {
    // Best effort never makes a controller wait for us. Latched topics need reliable delivery.
    bool latched = true;
    Subscription s;
    for (const auto& p : publishers) {
      latched &= p.qos_profile().durability() == rclcpp::DurabilityPolicy::TransientLocal &&
                 p.qos_profile().reliability() == rclcpp::ReliabilityPolicy::Reliable;
      rclcpp::QoS qos = p.qos_profile();
      if (qos.get_rmw_qos_profile().history == RMW_QOS_POLICY_HISTORY_UNKNOWN) qos.keep_last(10);
      s.metadata.offered_qos_profiles.push_back(qos);
    }
    rclcpp::QoS qos(latched ? 1 : 50);
    if (latched) qos.reliable().transient_local();
    else qos.best_effort();
    s.metadata.name = name;
    s.metadata.type = type;
    s.metadata.serialization_format = "cdr";
    s.topic = match;
    try {
      s.handle = node->create_generic_subscription(
          name, type, qos,
          [this, name, latched](std::shared_ptr<rclcpp::SerializedMessage> m) { receive(name, latched, m); });
      if (writer) writer->create_topic(s.metadata);
    } catch (const std::exception& e) {
      std::cerr << "FlightDeck cannot read " << name << ": " << e.what() << '\n';
    }
    subscriptions[name] = std::move(s);  // also after a failure, so it is not retried forever
  }

  void receive(const std::string& name, bool latched, std::shared_ptr<rclcpp::SerializedMessage> m) {
    std::lock_guard lock(mutex);
    const auto it = subscriptions.find(name);
    if (it == subscriptions.end()) return;
    const double t = now();
    if (latched) it->second.latched = m;
    write(it->second, m, t);
    queue.push_back({it->second.topic, t, m});
  }

  void write(const Subscription& s, std::shared_ptr<const rclcpp::SerializedMessage> m, double t) {
    if (!writer || !writeError.empty()) return;
    try {
      writer->write(m, s.metadata.name, s.metadata.type, rclcpp::Time(int64_t(t * 1e9)));
    } catch (const std::exception& e) {
      writeError = e.what();
    }
  }
};

RosListener::RosListener(const Topics& topics, int domain) : impl_(std::make_unique<Impl>(topics, domain)) {}
RosListener::~RosListener() { stopRecording(); }

std::vector<RosMessage> RosListener::drain() {
  std::lock_guard lock(impl_->mutex);
  return std::exchange(impl_->queue, {});
}

std::string RosListener::startRecording(const std::string& directory) {
  std::lock_guard lock(impl_->mutex);
  try {
    auto writer = std::make_unique<rosbag2_cpp::Writer>();
    rosbag2_storage::StorageOptions storage;
    storage.uri = directory;
    storage.storage_id = "mcap";
    writer->open(storage, {"cdr", "cdr"});
    for (const auto& [name, s] : impl_->subscriptions)
      if (s.handle) writer->create_topic(s.metadata);
    impl_->writer = std::move(writer);
    impl_->writeError.clear();
    for (const auto& [name, s] : impl_->subscriptions)
      if (s.latched) impl_->write(s, s.latched, now());
    return "";
  } catch (const std::exception& e) {
    return std::string("Could not start recording: ") + e.what();
  }
}

std::string RosListener::stopRecording() {
  std::lock_guard lock(impl_->mutex);
  if (!impl_->writer) return "";
  try {
    impl_->writer->close();
  } catch (const std::exception& e) {
    impl_->writeError = e.what();
  }
  impl_->writer.reset();
  return impl_->writeError.empty() ? "" : "Recording is incomplete: " + impl_->writeError;
}

// A recorder that was killed never wrote the signature at the end.
static bool complete(const std::filesystem::path& mcap) {
  std::ifstream in(mcap, std::ios::binary);
  std::string end(kMcapMagic.size(), '\0');
  in.seekg(-long(end.size()), std::ios::end);
  return in.read(end.data(), long(end.size())) && end == kMcapMagic;
}

Opened loadBag(const std::string& path, const Topics& topics, const std::set<Role>& wantedRoles) {
  auto data = std::make_shared<Dataset>();
  std::vector<std::string> warnings;
  std::string stopped;
  size_t bad = 0;
  try {
    rosbag2_cpp::Reader reader;
    rosbag2_storage::StorageOptions storage;
    storage.uri = path;
    if (!std::filesystem::is_directory(path)) {
      storage.storage_id = "mcap";
    } else if (!std::filesystem::exists(std::filesystem::path(path) / "metadata.yaml")) {
      // The recorder was killed before it could write the metadata. The MCAP file still reads.
      for (const auto& entry : std::filesystem::directory_iterator(path))
        if (entry.path().extension() == ".mcap") {
          storage.uri = entry.path();
          storage.storage_id = "mcap";
        }
    }
    bool whole = true;
    if (!std::filesystem::is_directory(storage.uri)) whole = complete(storage.uri);
    else
      for (const auto& entry : std::filesystem::directory_iterator(storage.uri))
        if (entry.path().extension() == ".mcap") whole &= complete(entry.path());
    if (!whole) warnings.push_back(kCutShort);
    reader.open(storage, {"cdr", "cdr"});
    std::map<std::string, TopicMatch> wanted;
    std::map<std::pair<Role, std::string>, std::string> newest;
    for (const auto& topic : reader.get_all_topics_and_types()) {
      const auto match = topics.match(topic.name, topic.type);
      if (!match || (!wantedRoles.empty() && !wantedRoles.count(match->role))) continue;
      auto [it, added] = newest.try_emplace({match->role, match->vehicle}, topic.name);
      if (!added) {
        if (wanted[it->second].version >= match->version) continue;
        wanted.erase(it->second);
        it->second = topic.name;
      }
      wanted[topic.name] = *match;
    }
    rosbag2_storage::StorageFilter filter;
    for (const auto& [name, match] : wanted) filter.topics.push_back(name);
    if (!wanted.empty()) reader.set_filter(filter);
    while (!wanted.empty() && reader.has_next()) {
      const auto m = reader.read_next();
      const auto it = wanted.find(m->topic_name);
      if (it == wanted.end()) continue;
      auto serialized = std::make_shared<rclcpp::SerializedMessage>(*m->serialized_data);
      bad += !apply({it->second, double(m->recv_timestamp) * 1e-9, serialized}, *data);
    }
  } catch (const std::exception& e) {
    stopped = std::string("Could not read all of the recording: ") + e.what();
  }
  if (data->flying().empty() && (wantedRoles.empty() || wantedRoles.count(Role::Odometry)))
    return {{}, {}, stopped.empty() ? "No vehicle odometry in this recording" : stopped};
  if (!stopped.empty()) warnings.push_back(stopped);
  if (bad) warnings.push_back(std::to_string(bad) + " messages did not match this build's px4_msgs and were skipped");
  return {data, warnings, ""};
}

}  // namespace fd
