#include "recording.hpp"

#include <filesystem>
#include <fstream>

#include "mavlink.hpp"

namespace fd {
namespace {
namespace fs = std::filesystem;

bool isBagFolder(const fs::path& path) {
  if (fs::exists(path / "metadata.yaml")) return true;
  for (const auto& entry : fs::directory_iterator(path))
    if (entry.path().extension() == ".mcap") return true;
  return false;
}

Opened openUlog(const std::string& path, const OpenOptions& options) {
  Opened o = loadUlog(path);
  if (!o.run) return o;
  Vehicle& v = o.run->vehicles.at("");
  const bool added = options.lemniscate && addLemniscate(v, *options.lemniscate);
  if (added || !v.reference.empty()) return o;
  o.warnings.push_back(options.lemniscate
      ? "No lemniscate added: this flight never climbed to the start height in offboard mode"
      : "This log has no position reference, so there is no tracking error. See PX4 logs in the README");
  return o;
}

Opened open(const std::string& path, const OpenOptions& options) {
  const bool folder = fs::is_directory(path);
  std::string magic(8, '\0');
  if (!folder) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {{}, {}, "Could not open this file"};
    in.read(magic.data(), long(magic.size()));
  }
  if (folder ? isBagFolder(path) : magic == kMcapMagic) {
    if (options.bag) return options.bag(path);
    return {{}, {}, "This is a ROS 2 bag, and opening one needs a build with ROS 2. This build opens PX4 .ulg and MAVLink .tlog files"};
  }
  if (magic.starts_with("ULog")) return openUlog(path, options);
  // A .tlog has no signature, so it is recognised by its checksums.
  if (!folder)
    if (Opened o = loadTlog(path); o.run || !o.error.empty()) return o;
  return {{}, {}, std::string("Not a recording that FlightDeck knows. This build opens PX4 .ulg") +
                      (options.bag ? ", MAVLink .tlog and ROS 2 bags" : " and MAVLink .tlog files")};
}
}  // namespace

Opened openRecording(const std::string& path, const OpenOptions& options) {
  try {
    return open(path, options);
  } catch (const std::exception& e) {
    return {{}, {}, std::string("Could not read this recording: ") + e.what()};
  }
}

}  // namespace fd
