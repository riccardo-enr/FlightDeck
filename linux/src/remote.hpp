// Lets a program of the same user drive the window: linux/flightdeck_mcp.py for Claude, or
// `flightdeck --project` from a launch file.
//
// One JSON object per line in each direction, over $XDG_RUNTIME_DIR/flightdeck.sock. Times are seconds
// from the start of the run, as the window shows them. Nothing here can reach the vehicle.
#pragma once

#include <QJsonObject>
#include <QLocalServer>
#include <QQuickWindow>

#include <optional>

#include "session.hpp"

// Sends one request to the window that is already open. Empty if there is none; an "error" if it
// refuses or does not answer.
std::optional<QJsonObject> askOpenWindow(const QJsonObject& request);

class Remote : public QObject {
  Q_OBJECT
 public:
  Remote(Session& session, QQuickWindow& window);

 private:
  QJsonObject handle(const QJsonObject& request);  // throws std::runtime_error with a reason
  QJsonObject state() const;
  void open(const QJsonObject& request);
  void show(const QJsonObject& request);
  QJsonObject compare(const QJsonObject& request);
  void record(bool on);
  void exportCsv(const QString& path);
  QJsonObject signalCurves(const QJsonObject& request) const;
  QJsonObject screenshot();

  Session& session_;
  QQuickWindow& window_;
  QLocalServer server_;
};
