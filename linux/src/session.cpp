#include "session.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuaternion>
#include <QSettings>
#include <QThreadPool>

#include "project.hpp"

namespace {
constexpr double kLiveHistory = 600;  // s
constexpr int kRecentProjects = 8;
constexpr double kDemoHistory = 30;   // s already flown when a demo starts
Session* instance = nullptr;

QString displayName(const std::string& vehicle) {
  if (vehicle.empty()) return "Vehicle";
  return QString::fromStdString(vehicle[0] == '/' ? vehicle.substr(1) : vehicle);
}

std::shared_ptr<fd::Dataset> demoRun(double errorScale, double seconds, double epoch) {
  auto data = std::make_shared<fd::Dataset>();
  fd::DemoVehicle vehicle;
  vehicle.errorScale = errorScale;
  for (long i = 0; i < long(seconds * fd::kDemoRate); ++i)
    fd::addDemoTick(*data, "/px4_1", vehicle, epoch, i);
  return data;
}

QSettings settings() { return QSettings(QSettings::IniFormat, QSettings::UserScope, "flightdeck", "flightdeck"); }

QStringList savedProjects() {
  QStringList files = settings().value("recentProjects").toStringList();
  files.removeIf([](const QString& file) { return !QFile::exists(file); });
  return files;
}
}  // namespace

Session* Session::create(QQmlEngine*, QJSEngine*) {
  QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
  return instance;
}

Session::Session(const Options& options, QObject* parent) : QObject(parent), options_(options) {
  instance = this;
  runs_.push_back({"Live", std::make_shared<fd::Dataset>()});
  recent_ = savedProjects();
  if (!options.config.isEmpty()) readProject(options.config);
  // At startup a domain set in the shell wins, as in the projects' own launch scripts.
  // A later switch names its project, so there the project's domain wins.
  if (qEnvironmentVariableIsSet("ROS_DOMAIN_ID")) project_.domain = -1;
  setSource(options.source);
  for (const QString& file : options.files) open(QUrl::fromLocalFile(QFileInfo(file).absoluteFilePath()));
  connect(&timer_, &QTimer::timeout, this, &Session::tick);
  clock_.start();
  timer_.start(33);
}

Session::~Session() {
  stopRecording();
  QThreadPool::globalInstance()->waitForDone();
  instance = nullptr;
}

bool Session::readProject(const QString& path) {
  const auto refuse = [&](const QString& why) { say(why); return false; };
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return refuse("Could not open " + path);
  QJsonParseError error;
  QByteArray text = file.readAll();
  if (path.endsWith(".toml")) {
    std::string problem;
    text = QByteArray::fromStdString(fd::tomlToJson(text.toStdString(), problem));
    if (!problem.empty()) return refuse(path + ", " + QString::fromStdString(problem));
  }
  const QJsonObject root = QJsonDocument::fromJson(text, &error).object();
  if (error.error != QJsonParseError::NoError) return refuse(path + ": " + error.errorString());
  Project next;
  QStringList problems;  // settings that are ignored
  next.name = root["name"].toString();
  if (const QString task = root["task"].toString("control"); task == "control" || task == "exploration") next.task = task;
  else problems << path + ": task must be \"control\" or \"exploration\", not \"" + task + "\"";
  if (const QString vehicle = root["vehicle"].toString("uav"); vehicle != "uav")
    problems << path + ": vehicle must be \"uav\", not \"" + vehicle + "\"";
  next.domain = root["domain"].toInt(-1);
  const QJsonObject topics = root["topics"].toObject(), offsets = root["vehicle_offsets"].toObject();
  if (const QJsonObject shape = root["ulog_lemniscate"].toObject(); !shape.isEmpty()) {
    fd::Lemniscate l;
    l.amplitude = shape["amplitude"].toDouble(l.amplitude);
    l.omega = shape["omega"].toDouble(l.omega);
    l.height = shape["height"].toDouble(l.height);
    l.startHeight = shape["start_height"].toDouble(l.startHeight);
    next.lemniscate = l;
  }
  for (auto it = topics.begin(); it != topics.end(); ++it)
    if (!next.topics.rename(it.key().toStdString(), it.value().toString().toStdString()))
      problems << path + ": unknown topic \"" + it.key() + "\"";
  for (auto it = offsets.begin(); it != offsets.end(); ++it) {
    const QJsonArray a = it.value().toArray();
    next.offsets[it.key().toStdString()] = {float(a.at(0).toDouble()), float(a.at(1).toDouble()),
                                            float(a.at(2).toDouble())};
  }
  project_ = std::move(next);
  rememberProject(path);
  say(problems.join("\n"));
  return true;
}

void Session::rememberProject(const QString& path) {
  const QString file = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
  recent_ = savedProjects();  // read again, as another window may have added some
  recent_.removeAll(file);
  recent_.prepend(file);
  recent_ = recent_.mid(0, kRecentProjects);
  settings().setValue("recentProjects", recent_);
}

QStringList Session::recentProjects() const {
  QStringList names;
  for (QString name : recent_) {
    if (name.endsWith("/flightdeck.toml")) name.chop(16);
    if (name.startsWith(QDir::homePath() + "/")) name.replace(0, QDir::homePath().size(), "~");
    names << name;
  }
  return names;
}

bool Session::loadProject(const QString& path, std::optional<int> launchDomain) {
  if (recording()) {
    say("Stop the recording before switching project");
    return false;
  }
  if (!readProject(path)) return false;
  if (launchDomain) project_.domain = *launchDomain >= 0 ? *launchDomain : std::max(project_.domain, 0);
  emit projectChanged();
  if (source_ == "ros") openSource("ros");  // with the new domain and topics, and none of the old data
  refreshOverview();
  emit viewChanged();
  emit frameChanged();
  return true;
}

void Session::say(const QString& text) {
  if (message_ == text) return;
  message_ = text;
  emit messageChanged();
}

QStringList Session::runs() const {
  QStringList names;
  for (const Run& r : runs_) names << r.name;
  return names;
}

QStringList Session::sources() const {
#ifdef FLIGHTDECK_ROS
  return {"ros", "mavlink", "demo"};
#else
  return {"mavlink", "demo"};
#endif
}

void Session::setSource(const QString& source) {
  if (source != source_ && sources().contains(source)) openSource(source);
}

void Session::openSource(const QString& source) {
  stopRecording();
  mavlink_.reset();
#ifdef FLIGHTDECK_ROS
  ros_.reset();
#endif
  runs_[0].data = std::make_shared<fd::Dataset>();
  source_ = source;
  runs_[0].name = source == "demo" ? "Simulation" : source == "ros" ? "Live · ROS 2" : "Live · MAVLink";
  try {
    if (source == "mavlink") {
      mavDecoder_ = {};
      mavlink_ = std::make_unique<fd::MavListener>(options_.mavlinkPort);
    }
#ifdef FLIGHTDECK_ROS
    if (source == "ros") ros_ = std::make_unique<fd::RosListener>(project_.topics, project_.domain);
#endif
  } catch (const std::exception& e) {
    say(QString::fromUtf8(e.what()));
  }
  if (source == "demo") {
    demoEpoch_ = fd::now() - kDemoHistory;
    demoTick_ = 0;
    if (runs_.size() == 1)
      runs_.push_back({"Simulated baseline", demoRun(2.2, 60, demoEpoch_ - 300)});
  }
  clearComparison();
  emit sourceChanged();
  emit runsChanged();
  run_ = -1;
  setRun(0);
}

void Session::setRun(int index) {
  if (index == run_ || index < 0 || index >= int(runs_.size())) return;
  run_ = index;
  vehicle_ = 0;
  segment_ = {0, 0};
  playing_ = live();
  obstacleRevision_ = waypointRevision_ = 0;
  refreshVehicles();
  // Vehicles appear one by one, so a replay opens where the shown vehicle has a position.
  refreshOverview();
  cursor_ = live() ? end() : current() && !current()->odometry.empty() ? current()->odometry.t.front() : start();
  viewStart_ = start();
  place();
  emit viewChanged();
  emit obstaclesChanged();
  emit waypointsChanged();
}

void Session::setVehicle(int index) {
  if (index == vehicle_ || index < 0 || index >= vehicleNames_.size()) return;
  vehicle_ = index;
  refreshOverview();
  emit viewChanged();
  emit frameChanged();
}

void Session::setPlaying(bool playing) {
  if (playing && !live() && cursor_ >= end()) cursor_ = start();
  playing_ = playing;
  emit viewChanged();
}

void Session::setCursor(double t) {
  if (playing_ && live()) setPlaying(false);
  cursor_ = t;
  place();
}

void Session::setWindow(double seconds) {
  window_ = seconds;
  viewStart_ = cursor_ - (live() && playing_ ? window_ : window_ / 2);
  place();
  emit viewChanged();
}

void Session::setSegment(double from, double to) {
  if (from > to) std::swap(from, to);
  segment_ = to - from < 0.05 ? std::pair{0.0, 0.0}
                              : std::pair{std::max(from, start()), std::min(to, end())};
  emit frameChanged();
}

void Session::place() {
  const double lo = start(), hi = end();
  cursor_ = std::clamp(cursor_, lo, std::max(lo, hi));
  if (live() && playing_) viewStart_ = cursor_ - window_;
  else if (cursor_ < viewStart_ || cursor_ > viewStart_ + window_) viewStart_ = cursor_ - window_ / 2;
  viewStart_ = std::max(lo, std::min(viewStart_, std::max(lo, hi) - window_));
  emit frameChanged();
}

void Session::refreshVehicles() {
  QStringList names;
  for (const auto& name : data().flying()) names << displayName(name);
  if (names == vehicleNames_) return;
  // Keep the same vehicle selected when another one appears before it in the list.
  const QString selected = vehicleNames_.value(vehicle_);
  vehicleNames_ = names;
  vehicle_ = std::max(0, int(names.indexOf(selected)));
  emit vehiclesChanged();
  emit viewChanged();
  refreshOverview();
}

void Session::tick() {
  const double elapsed = double(clock_.restart()) / 1000;
  fd::Dataset& feed = *runs_[0].data;
#ifdef FLIGHTDECK_ROS
  if (ros_)
    for (const auto& m : ros_->drain()) fd::apply(m, feed);
#endif
  if (mavlink_)
    for (const auto& m : mavlink_->drain()) mavDecoder_.apply(m.frame, m.t, feed);
  if (source_ == "demo") {
    fd::DemoVehicle a, b;
    b.phase = 6;
    for (const long until = long((fd::now() - demoEpoch_) * fd::kDemoRate); demoTick_ < until; ++demoTick_) {
      fd::addDemoTick(feed, "/px4_1", a, demoEpoch_, demoTick_);
      fd::addDemoTick(feed, "/px4_2", b, demoEpoch_, demoTick_);
    }
  }
  feed.trim(feed.end() - kLiveHistory);

  refreshVehicles();
  // Scanning a long flight is too slow for every frame, so a live one is rescanned each second.
  if (live() && end() - overviewAt_ >= 1) refreshOverview();
  if (const size_t n = data().obstacles.size(); n != obstacleRevision_) {
    obstacleRevision_ = n;
    emit obstaclesChanged();
  }
  if (const size_t n = data().waypoints.size(); n != waypointRevision_) {
    waypointRevision_ = n;
    emit waypointsChanged();
  }
  if (live()) {
    if (playing_) cursor_ = end();
    place();
  } else if (playing_) {
    cursor_ += elapsed * speed_;
    if (cursor_ >= end()) {
      playing_ = false;
      emit viewChanged();
    }
    place();
  }
}

const fd::Vehicle* Session::vehicleAt(int index) const {
  const auto names = data().flying();
  return index >= 0 && index < int(names.size()) ? &data().vehicles.at(names[size_t(index)]) : nullptr;
}

fd::Vec3 Session::offset(int vehicle) const {
  const auto it = project_.offsets.find(vehicleNames_.value(vehicle).toStdString());
  return it == project_.offsets.end() ? fd::Vec3{} : it->second;
}

QVariantMap Session::pose(int index) const {
  const fd::Vehicle* v = vehicleAt(index);
  const fd::Odometry* o = v ? v->odometry.at(cursor_) : nullptr;
  if (!o) return {{"valid", false}};
  const fd::Attitude* a = v->attitude.at(cursor_);
  const std::array<float, 4> q = a ? a->q : std::array<float, 4>{1, 0, 0, 0};
  // The scene's axes are NED's permuted, so a rotation keeps its angle and its axis is permuted.
  return {{"valid", true}, {"position", toScene(o->position + offset(index))},
          {"rotation", QQuaternion(q[0], toScene({q[1], q[2], q[3]}))}};
}

QVariantMap Session::telemetry() const {
  QVariantMap m;
  const fd::Vehicle* v = current();
  m["connected"] = v && std::max(v->end(), cursor_) - v->end() < 0.5 &&
                   (!live() || !playing_ || fd::now() - v->end() < 1);
  if (!v) return m;
  const double t = cursor_;
  if (const auto* a = v->attitude.at(t)) {
    const fd::Euler e = fd::toEuler(a->q);
    m["roll"] = e.roll;
    m["pitch"] = e.pitch;
    m["heading"] = e.yaw < 0 ? e.yaw + 360 : e.yaw;
  }
  if (const auto* o = v->odometry.at(t)) {
    m["altitude"] = -o->position.z;
    m["speed"] = o->velocity.norm();
  }
  if (const auto* w = v->wind.at(t); w && w->norm() > 0.05f) {
    const double from = std::atan2(-w->y, -w->x) * fd::kRadToDeg;  // winds are named by where they come from
    m["wind"] = w->norm();
    m["windFrom"] = from < 0 ? from + 360 : from;
    m["windTurn"] = QQuaternion::rotationTo({0, 1, 0}, toScene(*w));  // turns an upright arrow downwind
  }
  if (const auto* s = v->status.at(t, 5)) {
    m["mode"] = QString::fromStdString(s->mode);
    m["armed"] = s->armed;
  }
  if (const auto* b = v->battery.at(t, 10)) m["battery"] = *b * 100;
  if (const auto* g = v->gps.at(t, 5)) {
    static const char* fixes[] = {"No fix", "No fix", "2D fix", "3D fix", "DGPS", "RTK float", "RTK fixed"};
    m["gpsOk"] = g->fix >= 3;
    m["gps"] = (g->fix >= 0 && g->fix < 7 ? QString(fixes[g->fix]) : QString("Fix")) +
               (g->satellites < 0 ? QString() : QString(" · %1 sats").arg(g->satellites));
  }
  if (const auto* e = v->estimatorOk.at(t, 5)) m["estimator"] = bool(*e);
  if (const auto* r = v->roundTripMs.at(t, 5)) m["link"] = QString("%1 ms round trip").arg(*r, 0, 'f', 1);
  if (const auto* p = v->packetLoss.at(t, 5)) m["link"] = QString("%1% loss").arg(*p, 0, 'f', 1);
  if (project_.task == "exploration") {
    if (const auto* c = data().coverage.at(t, 1e9)) m["coverage"] = *c;
    double flown = 0;
    // Steps of 0.1 s, so that estimator noise at 100 Hz does not add up.
    const auto& o = v->odometry;
    for (size_t i = 0, last = 0, n = o.upper(t); i < n; ++i)
      if (o.t[i] - o.t[last] >= 0.1) flown += (o.v[i].position - o.v[last].position).norm(), last = i;
    m["flown"] = flown;
  }
  const bool chosen = hasSegment();
  const fd::Stats stats = fd::segmentStats(*v, chosen ? segment_.first : viewStart_,
                                           chosen ? segment_.second : viewStart_ + window_);
  m["rmse"] = stats.rmse;
  m["peak"] = stats.peak;
  m["peakTime"] = stats.peakTime;
  return m;
}

QVariantList Session::signalNames() const {
  QVariantList list;
  for (int s = 0; s < fd::kSignalCount; ++s) {
    const auto& i = fd::info(fd::Signal(s));
    list << QVariantMap{{"name", QString::fromUtf8(i.name)}, {"unit", QString::fromUtf8(i.unit)}};
  }
  return list;
}

void Session::refreshOverview() {
  overview_ = {};
  events_.clear();
  overviewAt_ = end();
  if (const fd::Vehicle* v = current()) {
    if (const auto& c = data().coverage; project_.task == "exploration" && !c.empty())
      // Coverage may come once a second, which would draw as gaps. It holds until the next one.
      for (double t = c.t.front(); t <= v->end(); t += 0.25) {
        overview_.t.push_back(t);
        overview_.v.push_back(*c.at(t, 1e9));
      }
    else if (v->has(fd::Signal::TrackingError)) overview_ = v->curve(fd::Signal::TrackingError, v->start(), v->end());
    else
      for (size_t i = 0; i < v->odometry.size(); ++i) {
        overview_.t.push_back(v->odometry.t[i]);
        overview_.v.push_back(-v->odometry.v[i].position.z);
      }
    events_ = fd::findEvents(*v);
  }
  emit overviewChanged();
}

void Session::setHover(double t) {
  if (t == hover_ || (std::isnan(t) && std::isnan(hover_))) return;
  hover_ = t;
  emit hoverChanged();
}

void Session::setSpeed(double speed) {
  speed_ = speed;
  emit viewChanged();
}

double Session::valueAt(int signal) const {
  const fd::Vehicle* v = current();
  return v && signal >= 0 && signal < fd::kSignalCount
             ? v->value(fd::Signal(signal), std::isnan(hover_) ? cursor_ : hover_) : fd::kNaN;
}

double Session::trueValueAt(int signal) const {
  const fd::Vehicle* v = current();
  const int axis = signal - int(fd::Signal::ForceX);
  if (!v || axis < 0 || axis > 2) return fd::kNaN;
  const auto* f = v->trueForce.at(std::isnan(hover_) ? cursor_ : hover_);
  return f ? (axis == 0 ? f->x : axis == 1 ? f->y : f->z) : fd::kNaN;
}

QVariantList Session::available() const {
  QVariantList list;
  if (const fd::Vehicle* v = current())
    for (int s = 0; s < fd::kSignalCount; ++s)
      if (v->has(fd::Signal(s))) list << s;
  return list;
}

QVariantList Session::layers() const {
  QVariantList list;
  if (const fd::Vehicle* v = current()) {
    if (!v->odometry.empty()) list << 0;
    if (!v->reference.empty() || !v->referencePath.empty()) list << 1;
    if (!v->prediction.empty()) list << 2;
    if (!v->samples.empty()) list << 3;
    if (!data().map.empty()) list << 4;
    if (!v->covariance.empty()) list << 5 << 6;
  }
  return list;
}

QVariantList Session::events() const {
  QVariantList list;
  for (const fd::Event& e : events_)
    list << QVariantMap{{"kind", int(e.kind)}, {"t", e.t}, {"label", QString::fromStdString(e.label)}};
  return list;
}

void Session::closeRun(int index) {
  if (index < 1 || index >= int(runs_.size())) return;
  clearComparison();
  const bool shown = index == run_;
  if (shown) setRun(0);
  runs_.erase(runs_.begin() + index);
  if (run_ > index) --run_;
  emit runsChanged();
  emit viewChanged();
}

QVariantList Session::obstacles() const {
  QVariantList list;
  if (data().obstacles.empty()) return list;
  static const char* shapes[] = {"#Cube", "#Sphere", "#Cylinder"};
  for (const fd::Obstacle& o : data().obstacles.v.back())
    list << QVariantMap{{"shape", shapes[o.shape]}, {"position", toScene(o.position)},
                        {"size", QVector3D(o.size.y, o.size.z, o.size.x)}, {"yaw", -o.yawDeg}};
  return list;
}

QVariantList Session::waypoints() const {
  QVariantList list;
  if (!data().waypoints.empty())
    for (const fd::Vec3& p : data().waypoints.v.back()) list << toScene(p);
  return list;
}

void Session::pick(const QVector3D& from, const QVector3D& to) {
  const QVector3D direction = (to - from).normalized();
  const auto names = data().flying();
  double best = 0.03, when = 0;  // about 1.7 degrees away from the click
  int who = -1;
  for (int i = 0; i < int(names.size()); ++i) {
    const auto& o = data().vehicles.at(names[size_t(i)]).odometry;
    for (size_t k = o.lower(viewStart_), n = o.upper(viewStart_ + window_); k < n; ++k) {
      const QVector3D p = toScene(o.v[k].position + offset(i)) - from;
      const float along = QVector3D::dotProduct(p, direction);
      if (along <= 0) continue;
      const double off = double((p - direction * along).length() / along);
      if (off < best) best = off, when = o.t[k], who = i;
    }
  }
  if (who < 0) return;
  setVehicle(who);
  setPlaying(false);
  setCursor(when);
}

void Session::open(const QUrl& url) {
  const QString path = url.toLocalFile();
  ++loading_;
  emit loadingChanged();
  QThreadPool::globalInstance()->start([this, path, options = fd::OpenOptions{project_.lemniscate, fd::bagReader(project_.topics)}] {
    const fd::Opened opened = fd::openRecording(path.toStdString(), options);
    QMetaObject::invokeMethod(this, [this, path, opened] {
      --loading_;
      emit loadingChanged();
      // Several files can be loading, so each adds its lines to what the others said.
      QStringList lines = message_.isEmpty() ? QStringList() : QStringList(message_);
      const QString name = QFileInfo(path).fileName();
      if (!opened.run) lines << name + ": " + QString::fromStdString(opened.error);
      for (const std::string& warning : opened.warnings) lines << name + ": " + QString::fromStdString(warning);
      say(lines.join("\n"));
      if (!opened.run) return;
      runs_.push_back({name, opened.run});
      emit runsChanged();
      setRun(int(runs_.size()) - 1);
    }, Qt::QueuedConnection);
  });
}

bool Session::canRecord() const { return source_ != "demo"; }

void Session::toggleRecording() {
  if (recording()) return stopRecording();
  const QString folder = QDir::homePath() + "/flightdeck/recordings";
  if (!QDir().mkpath(folder)) return say("Could not create " + folder);
  QString path = folder + "/" + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");
  std::string error = "This source cannot be recorded";
  if (mavlink_) error = mavlink_->startRecording((path += ".tlog").toStdString());
#ifdef FLIGHTDECK_ROS
  if (ros_) error = ros_->startRecording(path.toStdString());
#endif
  if (!error.empty()) return say(QString::fromStdString(error));
  recordingPath_ = path;
  emit recordingChanged();
}

void Session::stopRecording() {
  if (!recording()) return;
  std::string error;
  if (mavlink_) error = mavlink_->stopRecording();
#ifdef FLIGHTDECK_ROS
  if (ros_) error = ros_->stopRecording();
#endif
  say(error.empty() ? "Saved " + recordingPath_ : QString::fromStdString(error));
  recordingPath_.clear();
  emit recordingChanged();
}

void Session::exportSegment(const QUrl& url) {
  const fd::Vehicle* v = current();
  if (!v) return say("There is nothing to export yet");
  const QString path = url.toLocalFile();
  const double from = hasSegment() ? segment_.first : start(), to = hasSegment() ? segment_.second : end();
  const std::string error = fd::exportCsv(*v, from, to, path.toStdString());
  say(error.empty() ? "Saved " + path : QString::fromStdString(error));
}

QStringList Session::vehiclesOf(int run) const {
  QStringList names;
  if (run >= 0 && run < int(runs_.size()))
    for (const auto& name : runs_[size_t(run)].data->flying()) names << displayName(name);
  return names;
}

void Session::clearComparison() {
  comparison_ = {};
  emit comparisonChanged();
}

QVariantMap Session::comparison() const {
  const fd::Comparison& c = comparison_;
  if (!c.error.empty()) return {{"error", QString::fromStdString(c.error)}};
  if (c.measures.empty()) return {};
  QVariantList measures;
  for (const fd::Measure& m : c.measures)
    measures << QVariantMap{{"key", m.key}, {"name", m.name}, {"unit", m.unit}, {"better", int(m.better)}, {"a", m.a}, {"b", m.b}};
  return {{"measures", measures},
          {"duration", c.duration},
          {"startA", c.startA - comparedStartA_},
          {"startB", c.startB - comparedStartB_},
          {"referenceDifference", c.referenceDifference * 100}};
}

void Session::compare(int runA, int vehicleA, int runB, int vehicleB) {
  const auto find = [this](int run, int vehicle) -> const fd::Vehicle* {
    if (run < 0 || run >= int(runs_.size())) return nullptr;
    const auto& d = *runs_[size_t(run)].data;
    const auto names = d.flying();
    return vehicle >= 0 && vehicle < int(names.size()) ? &d.vehicles.at(names[size_t(vehicle)]) : nullptr;
  };
  const fd::Vehicle *a = find(runA, vehicleA), *b = find(runB, vehicleB);
  comparison_ = {};
  if (!a || !b) comparison_.error = "Choose two runs with vehicle data";
  else if (a == b) comparison_.error = "Choose two different runs or vehicles";
  else {
    // What the Flight page shows applies when run A is the run shown there.
    fd::Wanted wanted{a->start(), a->end(), false};
    if (runA == run_ && hasSegment()) wanted = {segment_.first, segment_.second, true};
    else if (runA == run_) wanted = {viewStart_, viewStart_ + window_, false};
    comparedStartA_ = runs_[size_t(runA)].data->start();
    comparedStartB_ = runs_[size_t(runB)].data->start();
    comparison_ = fd::compareTracking(*a, wanted, *b);
  }
  emit comparisonChanged();
}
