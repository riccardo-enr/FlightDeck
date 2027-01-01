#include "remote.hpp"

#include <QBuffer>
#include <QDeadlineTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QStandardPaths>

#include <cmath>
#include <stdexcept>

namespace {
constexpr qint64 kLongestRequest = 1 << 20;  // bytes

[[noreturn]] void fail(const QString& reason) { throw std::runtime_error(reason.toStdString()); }

std::optional<double> number(const QJsonObject& request, const char* key) {
  const QJsonValue v = request[QLatin1String(key)];
  if (v.isUndefined() || v.isNull()) return {};
  if (!v.isDouble()) fail(QString("%1 must be a number").arg(key));
  return v.toDouble();
}

std::optional<double> numberIn(const QJsonObject& request, const char* key, double lowest, double highest) {
  const auto v = number(request, key);
  if (v && (*v < lowest || *v > highest)) fail(QString("%1 must be from %2 to %3").arg(key).arg(lowest).arg(highest));
  return v;
}

std::optional<int> indexIn(const QJsonObject& request, const char* key, qsizetype count) {
  const auto v = number(request, key);
  if (v && (*v != std::floor(*v) || *v < 0 || *v >= double(count)))
    fail(QString("There is no %1 %2. There are %3, counted from 0").arg(key).arg(*v).arg(count));
  return v ? std::optional(int(*v)) : std::nullopt;
}

QString socketPath() {
  return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/flightdeck.sock";
}

double rounded(double v) { return std::round(v * 1e4) / 1e4; }  // NaN becomes null in JSON
}  // namespace

std::optional<QJsonObject> askOpenWindow(const QJsonObject& request) {
  QLocalSocket window;
  window.connectToServer(socketPath());
  if (!window.waitForConnected(200)) return {};
  window.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
  const QDeadlineTimer deadline(5000);
  while (!window.canReadLine())
    if (!window.waitForReadyRead(int(deadline.remainingTime())))
      return QJsonObject{{"error", "The open FlightDeck window did not answer"}};
  return QJsonDocument::fromJson(window.readLine()).object();
}

Remote::Remote(Session& session, QQuickWindow& window) : session_(session), window_(window) {
  const QString path = socketPath();
  server_.setSocketOptions(QLocalServer::UserAccessOption);
  // ponytail: only the first window can be driven. Name the socket after the process if that is not enough.
  QLocalSocket other;
  other.connectToServer(path);
  if (other.waitForConnected(200)) return;
  QLocalServer::removeServer(path);  // left behind by a crash
  if (!server_.listen(path)) {
    qWarning("Claude cannot drive this window: %s", qPrintable(server_.errorString()));
    return;
  }

  connect(&server_, &QLocalServer::newConnection, this, [this] {
    while (QLocalSocket* client = server_.nextPendingConnection()) {
      connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
      const auto read = [this, client] {
        while (client->canReadLine()) {
          QJsonObject reply;
          try {
            reply = handle(QJsonDocument::fromJson(client->readLine()).object());
          } catch (const std::exception& e) {
            reply = {{"error", QString::fromUtf8(e.what())}};
          }
          client->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n');
        }
        if (client->bytesAvailable() > kLongestRequest) client->abort();
      };
      connect(client, &QLocalSocket::readyRead, this, read);
      read();  // what arrived before the connection was taken
    }
  });
}

QJsonObject Remote::handle(const QJsonObject& request) {
  const QString what = request["do"].toString();
  if (what == "signals") return signalCurves(request);
  if (what == "screenshot") return screenshot();
  if (what == "compare") return compare(request);
  if (what == "open") open(request);
  else if (what == "project") {
    const QString path = request["path"].toString();
    if (!QFileInfo(path).isAbsolute()) fail("The project file needs an absolute path");
    if (!session_.loadProject(path, request["domain"].toInt(-1))) fail(session_.message());
  }
  else if (what == "show") show(request);
  else if (what == "record") record(request["on"].toBool());
  else if (what == "export") exportCsv(request["path"].toString());
  else if (what == "close") {
    const auto run = indexIn(request, "run", session_.runs().size());
    if (!run || *run == 0) fail("Choose a recording to close. Run 0 is the live source");
    session_.closeRun(*run);
  } else if (what != "state") fail("Unknown request \"" + what + "\"");
  return state();
}

QJsonObject Remote::state() const {
  const double start = session_.start();
  QJsonArray runs, moments, names;
  for (int i = 0; i < session_.runs().size(); ++i)
    runs << QJsonObject{{"run", i}, {"name", session_.runs()[i]}, {"vehicles", QJsonArray::fromStringList(session_.vehiclesOf(i))}};
  for (const fd::Event& e : session_.eventList())
    moments << QJsonObject{{"time", rounded(e.t - start)}, {"label", QString::fromStdString(e.label)}};
  for (const QVariant& s : session_.available()) names << QString::fromUtf8(fd::info(fd::Signal(s.toInt())).name);

  QVariantMap telemetry = session_.telemetry();
  telemetry.remove("windTurn");  // only for drawing
  if (telemetry.contains("peakTime")) telemetry["peakTime"] = telemetry["peakTime"].toDouble() - start;
  for (QVariant& v : telemetry)
    if (v.typeId() == QMetaType::Double || v.typeId() == QMetaType::Float) v = rounded(v.toDouble());

  return {{"project", session_.project()},
          {"task", session_.task()},
          {"source", session_.source()},
          {"runs", runs},
          {"run", session_.run()},
          {"vehicle", session_.vehicle()},
          {"page", window_.property("page").toInt() == 1 ? "compare" : "flight"},
          {"live", session_.live()},
          {"playing", session_.playing()},
          {"speed", session_.speed()},
          {"time", rounded(session_.cursor() - start)},
          {"duration", rounded(session_.end() - start)},
          {"view", QJsonArray{rounded(session_.viewStart() - start), rounded(session_.viewStart() + session_.window() - start)}},
          {"segment", session_.hasSegment() ? QJsonValue(QJsonArray{rounded(session_.segmentStart() - start),
                                                                    rounded(session_.segmentEnd() - start)})
                                            : QJsonValue()},
          {"telemetry", QJsonObject::fromVariantMap(telemetry)},
          {"signals", names},
          {"moments", moments},
          {"recording", session_.recording()},
          {"loading", session_.loading()},
          {"message", session_.message()}};
}

void Remote::open(const QJsonObject& request) {
  const QString source = request["source"].toString();
  if (!source.isEmpty() && !session_.sources().contains(source))
    fail("This build has these sources: " + session_.sources().join(", "));
  if (!source.isEmpty() && source != session_.source() && session_.recording())
    fail("Changing the source would end the recording. Stop it first");
  session_.dismissMessage();  // so that the next one is about this request
  if (!source.isEmpty()) {
    session_.setSource(source);
    session_.setRun(0);
  }
  for (const QJsonValue& file : request["files"].toArray()) session_.open(QUrl::fromLocalFile(file.toString()));
}

void Remote::show(const QJsonObject& request) {
  // Check everything before changing anything.
  const auto run = indexIn(request, "run", session_.runs().size());
  const auto vehicle = indexIn(request, "vehicle", session_.vehiclesOf(run.value_or(session_.run())).size());
  const auto time = number(request, "time");
  const auto window = numberIn(request, "window", 1, 600);
  const auto speed = numberIn(request, "speed", 0.1, 10);
  const QString page = request["page"].toString();
  if (!page.isEmpty() && page != "flight" && page != "compare") fail("page must be flight or compare");
  const QJsonValue segment = request["segment"];
  const QJsonArray ends = segment.toArray();
  if (!segment.isUndefined() && !segment.isNull() &&
      !(segment.isArray() && (ends.isEmpty() || (ends.size() == 2 && ends[0].isDouble() && ends[1].isDouble()))))
    fail("segment must be [from, to], or [] to clear it");

  if (run) session_.setRun(*run);
  if (vehicle) session_.setVehicle(*vehicle);
  if (speed) session_.setSpeed(*speed);
  const double start = session_.start();
  if (time) {
    session_.setPlaying(false);
    session_.setCursor(start + *time);
  }
  if (window) session_.setWindow(*window);
  if (ends.size() == 2) session_.setSegment(start + ends[0].toDouble(), start + ends[1].toDouble());
  else if (segment.isArray()) session_.setSegment(0, 0);
  if (request["playing"].isBool()) session_.setPlaying(request["playing"].toBool());
  if (!page.isEmpty()) window_.setProperty("page", page == "compare" ? 1 : 0);
}

QJsonObject Remote::compare(const QJsonObject& request) {
  const auto count = session_.runs().size();
  const auto a = indexIn(request, "run_a", count), b = indexIn(request, "run_b", count);
  if (!a || !b) fail("Choose run_a and run_b");
  const int vehicleA = indexIn(request, "vehicle_a", session_.vehiclesOf(*a).size()).value_or(0);
  const int vehicleB = indexIn(request, "vehicle_b", session_.vehiclesOf(*b).size()).value_or(0);
  // Through the page, so that its selectors show the same runs.
  QMetaObject::invokeMethod(&window_, "compare", Q_ARG(QVariant, *a), Q_ARG(QVariant, vehicleA),
                            Q_ARG(QVariant, *b), Q_ARG(QVariant, vehicleB));
  const QVariantMap result = session_.comparison();
  if (result.contains("error")) fail(result["error"].toString());
  QJsonObject runA, runB;
  for (const fd::Measure& m : session_.comparisonResult().measures) runA[m.key] = rounded(m.a), runB[m.key] = rounded(m.b);
  return {{"a", runA},
          {"b", runB},
          {"start_a", rounded(result["startA"].toDouble())},
          {"start_b", rounded(result["startB"].toDouble())},
          {"duration", rounded(result["duration"].toDouble())},
          {"reference_difference_cm", rounded(result["referenceDifference"].toDouble())}};
}

void Remote::record(bool on) {
  if (on == session_.recording()) return;
  if (on && !session_.canRecord()) fail("The simulation cannot be recorded");
  session_.dismissMessage();
  session_.toggleRecording();
  if (on != session_.recording()) fail(session_.message());
}

void Remote::exportCsv(const QString& path) {
  if (!QFileInfo(path).isAbsolute() || !path.endsWith(".csv")) fail("path must be an absolute path to a .csv file");
  if (QFileInfo::exists(path)) fail(path + " exists already. Choose another name");
  session_.dismissMessage();
  session_.exportSegment(QUrl::fromLocalFile(path));
  if (!session_.message().startsWith("Saved ")) fail(session_.message());
}

QJsonObject Remote::signalCurves(const QJsonObject& request) const {
  const fd::Vehicle* v = session_.current();
  if (!v) fail("There is no vehicle data yet");
  const double start = session_.start();
  const bool chosen = session_.hasSegment();
  const double from = start + number(request, "from").value_or((chosen ? session_.segmentStart() : session_.viewStart()) - start);
  const double to = start + number(request, "to").value_or(
      (chosen ? session_.segmentEnd() : session_.viewStart() + session_.window()) - start);
  if (from >= to) fail("from must be before to");
  const auto points = size_t(numberIn(request, "points", 2, 2000).value_or(200));

  const auto position = [&](int axis, bool reference) {
    fd::Curve c;
    size_t next = 0;
    for (size_t i = v->odometry.lower(from), n = v->odometry.upper(to); i < n; ++i) {
      const double t = v->odometry.t[i];
      const auto p = reference ? v->referenceAt(t, next) : std::optional(v->odometry.v[i].position);
      c.t.push_back(t);
      c.v.push_back(!p ? fd::kNaN : axis == 0 ? p->x : axis == 1 ? p->y : p->z);
    }
    return c;
  };
  static const QStringList axes{"north", "east", "down"};

  QJsonObject curves;
  for (const QJsonValue& value : request["names"].toArray()) {
    const QString name = value.toString();
    fd::Curve c;
    QString unit = "m";
    if (const auto axis = axes.indexOf(name.section(' ', 1)); axis >= 0 && name.startsWith("Position ")) c = position(int(axis), false);
    else if (axis >= 0 && name.startsWith("Reference ")) c = position(int(axis), true);
    else {
      int s = 0;
      while (s < fd::kSignalCount && name != QString::fromUtf8(fd::info(fd::Signal(s)).name)) ++s;
      if (s == fd::kSignalCount) fail("There is no signal \"" + name + "\". The state lists them");
      c = v->curve(fd::Signal(s), from, to);
      unit = QString::fromUtf8(fd::info(fd::Signal(s)).unit);
    }
    c = fd::thin(c, points);
    QJsonArray t, values;
    for (size_t i = 0; i < c.t.size(); ++i) t << rounded(c.t[i] - start), values << rounded(c.v[i]);
    curves[name] = QJsonObject{{"unit", unit}, {"time", t}, {"value", values}};
  }
  const fd::Stats s = fd::segmentStats(*v, from, to);
  return {{"from", rounded(from - start)},
          {"to", rounded(to - start)},
          {"stats", QJsonObject{{"rmse_cm", rounded(s.rmse)}, {"rmse_horizontal_cm", rounded(s.rmseXY)},
                                {"rmse_vertical_cm", rounded(s.rmseZ)}, {"peak_cm", rounded(s.peak)},
                                {"peak_time", rounded(s.peakTime - start)}, {"solver_mean_ms", rounded(s.solverMean)},
                                {"solver_peak_ms", rounded(s.solverPeak)}, {"controller_mean_hz", rounded(s.frequencyMean)}}},
          {"curves", curves}};
}

QJsonObject Remote::screenshot() {
  QImage image = window_.grabWindow();
  if (image.isNull()) fail("The window could not be drawn. It may be minimised");
  if (image.width() > 1600) image = image.scaledToWidth(1600, Qt::SmoothTransformation);
  QByteArray png;
  QBuffer buffer(&png);
  if (!image.save(&buffer, "PNG")) fail("The screenshot could not be saved as PNG");
  return {{"png", QString::fromLatin1(png.toBase64())}};
}
