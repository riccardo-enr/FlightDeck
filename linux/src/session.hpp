// Everything the interface shows: the runs, the shared time cursor and the current source.
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QVector3D>

#include <deque>
#include <memory>

#include "analysis.hpp"
#include "bag.hpp"
#include "comparison.hpp"
#include "dataset.hpp"
#include "demo.hpp"
#include "listener.hpp"
#include "topics.hpp"
#ifdef FLIGHTDECK_ROS
#include "ros_io.hpp"
#endif

struct Options {
  QString source;  // "ros", "mavlink" or "demo"
  int mavlinkPort = 14550;
  QString config;
  QStringList files;
};

class Session : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  Q_PROPERTY(QStringList runs READ runs NOTIFY runsChanged)
  Q_PROPERTY(int run READ run WRITE setRun NOTIFY viewChanged)
  Q_PROPERTY(QStringList vehicles READ vehicles NOTIFY vehiclesChanged)
  Q_PROPERTY(int vehicle READ vehicle WRITE setVehicle NOTIFY viewChanged)
  Q_PROPERTY(QStringList sources READ sources CONSTANT)
  Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
  Q_PROPERTY(bool live READ live NOTIFY viewChanged)
  Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY viewChanged)
  Q_PROPERTY(double cursor READ cursor WRITE setCursor NOTIFY frameChanged)
  Q_PROPERTY(double start READ start NOTIFY frameChanged)
  Q_PROPERTY(double end READ end NOTIFY frameChanged)
  Q_PROPERTY(double viewStart READ viewStart NOTIFY frameChanged)
  Q_PROPERTY(double window READ window WRITE setWindow NOTIFY viewChanged)
  Q_PROPERTY(double segmentStart READ segmentStart NOTIFY frameChanged)
  Q_PROPERTY(double segmentEnd READ segmentEnd NOTIFY frameChanged)
  Q_PROPERTY(bool hasSegment READ hasSegment NOTIFY frameChanged)
  Q_PROPERTY(QVariantMap telemetry READ telemetry NOTIFY frameChanged)
  Q_PROPERTY(QVariantList signalNames READ signalNames CONSTANT)
  // Indexes of the signals and scene layers that the shown vehicle has data for.
  Q_PROPERTY(QVariantList available READ available NOTIFY overviewChanged)
  Q_PROPERTY(QVariantList layers READ layers NOTIFY overviewChanged)
  Q_PROPERTY(QVariantList events READ events NOTIFY overviewChanged)
  Q_PROPERTY(double hover READ hover WRITE setHover NOTIFY hoverChanged)
  Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY viewChanged)
  Q_PROPERTY(int mavlinkPort READ mavlinkPort CONSTANT)
  // From the project's flightdeck.toml.
  Q_PROPERTY(QString project READ project NOTIFY projectChanged)
  Q_PROPERTY(QString task READ task NOTIFY projectChanged)  // "control" or "exploration"
  Q_PROPERTY(int domain READ domain NOTIFY projectChanged)  // -1 when ROS_DOMAIN_ID decides
  Q_PROPERTY(QStringList recentProjects READ recentProjects NOTIFY projectChanged)  // folders, newest first
  Q_PROPERTY(QVariantList obstacles READ obstacles NOTIFY obstaclesChanged)
  Q_PROPERTY(QVariantList waypoints READ waypoints NOTIFY waypointsChanged)
  Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
  Q_PROPERTY(bool canRecord READ canRecord NOTIFY sourceChanged)
  Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
  Q_PROPERTY(QString message READ message NOTIFY messageChanged)
  Q_PROPERTY(QVariantMap comparison READ comparison NOTIFY comparisonChanged)

 public:
  explicit Session(const Options& options, QObject* parent = nullptr);
  ~Session() override;
  static Session* create(QQmlEngine*, QJSEngine*);

  QStringList runs() const;
  int run() const { return run_; }
  void setRun(int index);
  QStringList vehicles() const { return vehicleNames_; }
  int vehicle() const { return vehicle_; }
  void setVehicle(int index);
  QStringList sources() const;
  QString source() const { return source_; }
  void setSource(const QString& source);
  bool live() const { return run_ == 0; }
  bool playing() const { return playing_; }
  void setPlaying(bool playing);
  double cursor() const { return cursor_; }
  void setCursor(double t);
  double start() const { return data().start(); }
  double end() const { return data().end(); }
  double viewStart() const { return viewStart_; }
  double window() const { return window_; }
  void setWindow(double seconds);
  bool hasSegment() const { return segment_.second > segment_.first; }
  double segmentStart() const { return segment_.first; }
  double segmentEnd() const { return segment_.second; }
  QVariantMap telemetry() const;
  QVariantList signalNames() const;
  QVariantList available() const;
  QVariantList layers() const;
  QVariantList events() const;
  double hover() const { return hover_; }
  void setHover(double t);
  double speed() const { return speed_; }
  void setSpeed(double speed);
  int mavlinkPort() const { return options_.mavlinkPort; }
  QString project() const { return project_.name; }
  QString task() const { return project_.task; }
  int domain() const { return project_.domain; }
  QStringList recentProjects() const;
  QVariantList obstacles() const;
  QVariantList waypoints() const;
  bool recording() const { return !recordingPath_.isEmpty(); }
  bool canRecord() const;
  bool loading() const { return loading_ > 0; }
  QString message() const { return message_; }
  QVariantMap comparison() const;  // empty before the first comparison

  // Replaces every project setting and reconnects ROS 2. False, with a message and nothing changed,
  // if the file cannot be read or a recording is running. A launch gives its own ROS_DOMAIN_ID, or -1 if it
  // has none: it wins over the file's domain, and without either the domain is 0, whatever this window's is.
  bool loadProject(const QString& path, std::optional<int> launchDomain = {});
  Q_INVOKABLE void openRecentProject(int index) { loadProject(recent_.value(index)); }
  Q_INVOKABLE void open(const QUrl& file);
  Q_INVOKABLE void closeRun(int index);
  Q_INVOKABLE void toggleRecording();
  Q_INVOKABLE void exportSegment(const QUrl& file);
  Q_INVOKABLE void setSegment(double from, double to);
  Q_INVOKABLE double valueAt(int signal) const;  // at the pointer, or else at the cursor
  Q_INVOKABLE double trueValueAt(int signal) const;  // the simulator's, NaN for all but the HOSM force
  Q_INVOKABLE QStringList vehiclesOf(int run) const;
  Q_INVOKABLE void compare(int runA, int vehicleA, int runB, int vehicleB);
  Q_INVOKABLE void clearComparison();
  Q_INVOKABLE QVariantMap pose(int vehicle) const;
  // Moves the cursor to the point on the shown trajectory nearest a ray through the scene.
  Q_INVOKABLE void pick(const QVector3D& from, const QVector3D& to);
  Q_INVOKABLE void dismissMessage() { say(""); }

  const fd::Dataset& data() const { return *runs_[size_t(run_)].data; }
  const fd::Vehicle* vehicleAt(int index) const;
  const fd::Vehicle* current() const { return vehicleAt(vehicle_); }
  fd::Vec3 offset(int vehicle) const;
  // Tracking error over the whole run, or altitude when there is no reference.
  const fd::Curve& overview() const { return overview_; }
  const std::vector<fd::Event>& eventList() const { return events_; }
  const fd::Comparison& comparisonResult() const { return comparison_; }

 signals:
  void projectChanged();
  void overviewChanged();
  void hoverChanged();
  void runsChanged();
  void vehiclesChanged();
  void viewChanged();
  void frameChanged();
  void sourceChanged();
  void obstaclesChanged();
  void waypointsChanged();
  void recordingChanged();
  void loadingChanged();
  void messageChanged();
  void comparisonChanged();

 private:
  struct Project {
    QString name, task = "control";
    int domain = -1;
    fd::Topics topics;
    std::map<std::string, fd::Vec3> offsets;
    std::optional<fd::Lemniscate> lemniscate;  // reference to rebuild for .ulg logs
  };
  struct Run { QString name; std::shared_ptr<fd::Dataset> data; };
  void tick();
  void place();  // keeps the cursor inside the data and the window around the cursor
  void refreshVehicles();
  void refreshOverview();
  void stopRecording();
  void openSource(const QString& source);  // also opens the current one again
  bool readProject(const QString& path);
  void rememberProject(const QString& path);
  void say(const QString& text);

  Options options_;
  Project project_;
  QStringList recent_;  // project files, newest first
  std::deque<Run> runs_;  // the first is always the live source
  int run_ = 0, vehicle_ = 0, loading_ = 0;
  QStringList vehicleNames_;
  QString source_, message_, recordingPath_;
  bool playing_ = true;
  double cursor_ = 0, viewStart_ = 0, window_ = 20;
  std::pair<double, double> segment_{0, 0};
  size_t obstacleRevision_ = 0, waypointRevision_ = 0;
  fd::Curve overview_;
  std::vector<fd::Event> events_;
  double overviewAt_ = 0, hover_ = fd::kNaN, speed_ = 1;
  fd::Comparison comparison_;
  double comparedStartA_ = 0, comparedStartB_ = 0;  // of the two runs

  std::unique_ptr<fd::MavListener> mavlink_;
  fd::MavDecoder mavDecoder_;
#ifdef FLIGHTDECK_ROS
  std::unique_ptr<fd::RosListener> ros_;
#endif
  double demoEpoch_ = 0;
  long demoTick_ = 0;
  QTimer timer_;
  QElapsedTimer clock_;
};

// NED metres to Qt Quick 3D metres: x east, y up, z south.
inline QVector3D toScene(const fd::Vec3& p) { return {p.y, -p.z, -p.x}; }
