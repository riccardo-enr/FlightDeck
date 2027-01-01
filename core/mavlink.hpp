// Read-only MAVLink decoding and .tlog replay.
//
// Decodes the handful of messages FlightDeck shows. There is no code here to send any.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "dataset.hpp"

namespace fd {

struct MavFrame {
  uint8_t sequence = 0, system = 0, component = 0;
  uint32_t message = 0;
  std::array<uint8_t, 255> payload{};  // zero-filled past the received length
  std::vector<uint8_t> raw;
};

// Splits a byte stream into checksummed frames. Handles MAVLink 1 and 2, signed or not.
class MavParser {
 public:
  void feed(const uint8_t* data, size_t size, const std::function<void(MavFrame&&)>& onFrame);

 private:
  std::vector<uint8_t> buffer_;
};

// Turns frames into telemetry. Keep one per dataset.
class MavDecoder {
 public:
  void apply(const MavFrame& frame, double receivedAt, Dataset& data);

 private:
  struct System {
    bool haveClock = false;
    double clockOffset = 0, lastBoot = 0, lastPosition = -1e9;
    bool haveLocal = false, haveOrigin = false;
    double originLat = 0, originLon = 0;  // degrees; only for vehicles without a local position
    int sequence = -1;
    long received = 0, lost = 0;
    double lossSince = 0;
  };
  double stamp(System& s, uint32_t bootMs, double receivedAt);
  std::map<int, System> systems_;
};

// No run and no error means that this is not a .tlog.
Opened loadTlog(const std::string& path);

}  // namespace fd
