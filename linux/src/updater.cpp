#include "updater.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QNetworkReply>
#include <QStandardPaths>

#include <unistd.h>

Updater::Updater(QObject* parent) : QObject(parent) {
  if (!qEnvironmentVariableIsSet("FLIGHTDECK_PX4_WS")) return;
  // GitHub redirects this page to the release's tag.
  auto* reply = network_.head(QNetworkRequest(QUrl("https://github.com/riccardo-enr/FlightDeck/releases/latest")));
  connect(reply, &QNetworkReply::finished, this, [this, reply] {
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) return;  // offline: ask again at the next start
    version_ = newerRelease(reply->url(), QCoreApplication::applicationVersion());
    if (!version_.isEmpty()) say("FlightDeck " + version_ + " is available. Do you want to update?", true);
  });
}

void Updater::install() {
  if (!offered_ || running()) return;
  const QString url = "https://raw.githubusercontent.com/riccardo-enr/FlightDeck/v" + version_ + "/install.py";
  const QString ws = qEnvironmentVariable("FLIGHTDECK_PX4_WS");
  const QStringList choice = ws.isEmpty() ? QStringList{"--no-ros"} : QStringList{"--px4-ws", ws};

  const QString folder = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
  QDir().mkpath(folder);
  const QString log = folder + "/update.log";
  // A file, not a pipe, so that the update also finishes if the window is closed.
  process_.setProcessChannelMode(QProcess::MergedChannels);
  process_.setStandardOutputFile(log);
  // Away from the terminal FlightDeck was started in, where sudo would wait for a password unseen.
  process_.setChildProcessModifier([] { ::setsid(); });
  connect(&process_, &QProcess::finished, this, [=, this](int code, QProcess::ExitStatus status) {
    if (status == QProcess::NormalExit && code == 0)
      say("FlightDeck " + version_ + " is installed. Close and reopen FlightDeck to use it.");
    else
      say("The update to " + version_ + " failed. " + log + " says why. To update in a terminal, which can also install "
          "missing packages, run:\ncurl -fsSL " + url + " | python3 - --version " + version_ +
          (ws.isEmpty() ? " --no-ros" : " --px4-ws \"" + ws + "\""));
  }, Qt::SingleShotConnection);
  process_.start("/bin/bash", QStringList{"-c",
      "set -o pipefail; curl -fsSL \"$0\" | nice -n 19 /usr/bin/python3 - \"$@\"", url, "--version", version_} + choice);
  say("Updating to FlightDeck " + version_ + ". This takes a few minutes. You can keep working.");
}

void Updater::say(const QString& text, bool offered) {
  text_ = text;
  offered_ = offered;
  emit changed();
}
