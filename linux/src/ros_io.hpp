// ROS 2 input: live subscriptions, MCAP recording and MCAP replay. Only built with ROS 2.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "dataset.hpp"
#include "topics.hpp"

namespace rclcpp { class SerializedMessage; }

namespace fd {

struct RosMessage {
  TopicMatch topic;
  double t;
  std::shared_ptr<const rclcpp::SerializedMessage> data;
};

// Adds one message to the dataset. Malformed messages are ignored; returns false for those.
bool apply(const RosMessage& message, Dataset& data);

// Subscribes to every matching topic as it appears. Creates no publishers, services or clients.
class RosListener {
 public:
  // A negative domain means the one in ROS_DOMAIN_ID.
  explicit RosListener(const Topics& topics, int domain = -1);
  ~RosListener();
  std::vector<RosMessage> drain();
  std::string startRecording(const std::string& directory);  // "" on success
  std::string stopRecording();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// Reads an .mcap file or a rosbag2 directory.
std::shared_ptr<Dataset> loadBag(const std::string& path, const Topics& topics, std::string& error);

}  // namespace fd
