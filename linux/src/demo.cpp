#include "demo.hpp"

namespace fd {

namespace {
constexpr double kW = 0.35, kGravity = 9.81;

// 0 to 1 and back over `length` seconds, starting `delay` seconds into every 20 s.
double pulse(double t, double delay, double length) {
  const double x = (std::fmod(t, 20.0) - 11 - delay) / length;
  return x > 0 && x < 1 ? std::pow(std::sin(M_PI * x), 4) : 0;
}

std::array<float, 4> multiply(const std::array<float, 4>& a, const std::array<float, 4>& b) {
  return {a[0] * b[0] - a[1] * b[1] - a[2] * b[2] - a[3] * b[3],
          a[0] * b[1] + a[1] * b[0] + a[2] * b[3] - a[3] * b[2],
          a[0] * b[2] - a[1] * b[3] + a[2] * b[0] + a[3] * b[1],
          a[0] * b[3] + a[1] * b[2] - a[2] * b[1] + a[3] * b[0]};
}
}  // namespace

Vec3 DemoVehicle::referenceAt(double t) const {
  const double a = kW * (t + phase);
  return origin + Vec3{float(6 * std::sin(a)), float(4 * std::sin(2 * a)),
                       float(-3 - 0.8 * std::sin(a * 1.5))};
}

Vec3 DemoVehicle::positionAt(double t) const {
  const Vec3 ahead = referenceAt(t) - referenceAt(t - 0.1);
  const float overshoot = float((0.4 + 5.5 * pulse(t, 0.5, 2.4)) * errorScale);
  const Vec3 wander{float(0.05 * std::sin(1.7 * t) + 0.02 * std::sin(6.1 * t)),
                    float(0.05 * std::cos(1.3 * t) + 0.02 * std::sin(5.3 * t)),
                    float(0.03 * std::sin(0.9 * t))};
  return referenceAt(t) + ahead * overshoot + wander * float(errorScale);
}

DemoFrame DemoVehicle::frame(double t, bool withPaths) const {
  const auto tilt = [this](double at) {
    const float h = 0.05f;
    const Vec3 a = (positionAt(at + h) - positionAt(at) * 2 + positionAt(at - h)) * (1 / (h * h));
    const float roll = std::atan2(a.y, float(kGravity)), pitch = -std::atan2(a.x, float(kGravity));
    return multiply({std::cos(pitch / 2), 0, std::sin(pitch / 2), 0},
                    {std::cos(roll / 2), std::sin(roll / 2), 0, 0});
  };
  DemoFrame f;
  const float h = 0.02f;
  f.odometry.position = positionAt(t);
  f.odometry.velocity = (positionAt(t + h) - positionAt(t - h)) * (0.5f / h);
  f.attitude.q = tilt(t);
  const auto before = tilt(t - h), after = tilt(t + h);
  const auto d = multiply({before[0], -before[1], -before[2], -before[3]}, after);
  f.attitude.rates = Vec3{d[1], d[2], d[3]} * (1 / h);
  f.reference = referenceAt(t);
  f.force = {float(1.3 * std::sin(0.8 * t) + 2.4 * pulse(t, 0.2, 2.6)),
             float(0.7 * std::cos(0.6 * t)), float(0.25 * std::sin(1.1 * t))};
  f.command.rates = f.attitude.rates * 1.05f;
  f.command.thrust = float(0.52 + 0.03 * std::cos(2 * t) + 0.12 * pulse(t, 0.6, 2.0));
  f.solverMs = float(6 + 0.7 * std::sin(6 * t) + 0.3 * std::sin(41 * t) + 12 * pulse(t, 0, 1.5));
  f.commandSent = f.solverMs < 10 || long(std::llround(t * kDemoRate)) % 2 == 0;
  if (!withPaths) return f;
  const Vec3 offset = f.odometry.position - f.reference;
  for (int i = 0; i <= 25; ++i)
    f.referencePath.push_back(referenceAt(t + i * 0.08));
  for (int i = 0; i <= 25; ++i)
    f.prediction.push_back(f.referencePath[size_t(i)] + offset * std::exp(-0.12f * float(i)));
  for (int k = 0; k < 24; ++k) {
    const double angle = k * 2.399963, radius = 0.25 + 0.75 * std::fmod(k * 0.618, 1.0);
    Line line;
    for (int i = 0; i <= 25; ++i) {
      const double s = 0.0016 * i * i * radius;
      line.push_back(f.prediction[size_t(i)] +
                     Vec3{float(s * std::cos(angle + t)), float(s * std::sin(angle + t)),
                          float(0.6 * s * std::sin(2 * angle + t))});
    }
    f.samples.push_back(std::move(line));
  }
  return f;
}

Line demoWaypoints() {
  const DemoVehicle v;
  Line points;
  for (int i = 0; i < 8; ++i) points.push_back(v.referenceAt(i * 2 * M_PI / kW / 8));
  return points;
}

std::vector<Obstacle> demoObstacles() {
  return {{Obstacle::Box, {3.2f, 0, -1.25f}, {1, 1, 2.5f}, 20},
          {Obstacle::Cylinder, {-3.4f, 0, -1.6f}, {0.8f, 0.8f, 3.2f}, 0},
          {Obstacle::Sphere, {0, 3.6f, -1}, {1.1f, 1.1f, 1.1f}, 0}};
}

void addDemoTick(Dataset& data, const std::string& name, const DemoVehicle& vehicle,
                 double epoch, long tick) {
  const double t = double(tick) / kDemoRate, now = epoch + t;
  if (tick == 0 && data.obstacles.empty()) {
    data.obstacles.add(now, demoObstacles());
    data.waypoints.add(now, demoWaypoints());
  }
  const bool withPaths = tick % 5 == 0;
  DemoFrame f = vehicle.frame(t, withPaths);
  Vehicle& v = data.vehicles[name];
  v.odometry.add(now, f.odometry);
  v.attitude.add(now, f.attitude);
  v.reference.add(now, f.reference);
  v.force.add(now, f.force);
  if (f.commandSent) {
    v.command.add(now, f.command);
    v.solverMs.add(now, f.solverMs);
  }
  if (withPaths) {
    v.referencePath.add(now, std::move(f.referencePath));
    v.prediction.add(now, std::move(f.prediction));
    v.samples.add(now, std::move(f.samples));
  }
  if (tick % 50 == 0) {
    v.battery.add(now, float(std::max(0.2, 0.84 - t / 1500)));
    v.status.add(now, {true, "OFFBOARD"});
    v.gps.add(now, {3, 18});
    v.estimatorOk.add(now, 1);
    v.roundTripMs.add(now, float(3 + std::sin(t)));
  }
}

}  // namespace fd
