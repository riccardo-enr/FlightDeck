// Offers the latest release when it is newer than this program, and installs it with its own install.py.
// Only for a FlightDeck that install.py installed: its launcher sets FLIGHTDECK_PX4_WS.
#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QProcess>
#include <QQmlEngine>
#include <QUrl>
#include <QVersionNumber>

// The version on a release's page, such as .../releases/tag/v0.3.0, or "" if it is not newer than `current`.
inline QString newerRelease(const QUrl& page, const QString& current) {
  const QString tag = page.path().section("/releases/tag/v", 1);
  const auto version = QVersionNumber::fromString(tag);
  // Only plain numbers: this ends up in a URL and a command line.
  return version.toString() == tag && version > QVersionNumber::fromString(current) ? tag : QString();
}

class Updater : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  Q_PROPERTY(QString text READ text NOTIFY changed)  // "" when there is nothing to say
  Q_PROPERTY(bool offered READ offered NOTIFY changed)
  Q_PROPERTY(bool running READ running NOTIFY changed)

 public:
  explicit Updater(QObject* parent = nullptr);
  ~Updater() override { process_.disconnect(this); }  // closing the window must not report a failed update
  QString text() const { return text_; }
  bool offered() const { return offered_; }
  bool running() const { return process_.state() != QProcess::NotRunning; }
  Q_INVOKABLE void install();
  Q_INVOKABLE void dismiss() { say({}); }

 signals:
  void changed();

 private:
  void say(const QString& text, bool offered = false);

  QNetworkAccessManager network_;
  QProcess process_;
  QString version_, text_;
  bool offered_ = false;
};
