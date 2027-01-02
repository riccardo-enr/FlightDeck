// Switches a running session between project files, without a window.
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

#include "check.hpp"
#include "session.hpp"
#include "updater.hpp"

int main(int argc, char** argv) {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qputenv("QT_QPA_PLATFORMTHEME", "none");
  qputenv("ROS_DOMAIN_ID", "7");
  QGuiApplication app(argc, argv);

  const auto newer = [](const char* page) { return newerRelease(QUrl(page), "0.9.0"); };
  CHECK(newer("https://github.com/o/r/releases/tag/v0.10.0") == "0.10.0");  // by number, not by letter
  CHECK(newer("https://github.com/o/r/releases/tag/v0.9.0").isEmpty());
  CHECK(newer("https://github.com/o/r/releases/tag/v0.8.5").isEmpty());
  CHECK(newer("https://github.com/o/r/releases/tag/v1.0.0;ls").isEmpty());
  CHECK(newer("https://github.com/o/r/releases").isEmpty());  // no release yet

  QTemporaryDir folder;
  qputenv("HOME", folder.path().toUtf8());  // recordings go there
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, folder.filePath("config"));
  const auto write = [&](const QString& name, const QByteArray& text) {
    QFile file(folder.filePath(name));
    CHECK(file.open(QIODevice::WriteOnly) && file.write(text) == text.size());
    return file.fileName();
  };
  const QString exploration = write("exploration.toml",
      "name = 'Explore'\ntask = 'exploration'\ndomain = 42\n[vehicle_offsets]\n'px4_1' = [1, 2, 3]\n");
  const QString control = write("control.toml", "name = 'Control'\n");
  const QString broken = write("broken.toml", "name = 'Broken'\ntask = \n");

  Options options;
  options.source = "demo";
  options.config = exploration;
  options.mavlinkPort = 14998;
  Session session(options);
  CHECK(session.project() == "Explore" && session.task() == "exploration");
  CHECK(session.domain() == -1);  // at startup the shell's domain wins
  for (int i = 0; i < 100 && session.vehicles().isEmpty(); ++i) QTest::qWait(20);
  CHECK(session.vehicles().value(0) == "px4_1" && session.offset(0).x == 1);

  int changes = 0;
  QObject::connect(&session, &Session::projectChanged, [&] { ++changes; });
  CHECK(session.loadProject(control) && changes == 1);
  CHECK(session.project() == "Control" && session.task() == "control" && session.domain() == -1);
  CHECK(session.offset(0).x == 0);  // nothing is left from the previous project

  CHECK(session.loadProject(exploration) && changes == 2);
  CHECK(session.domain() == 42);  // a switch uses the project's domain
  CHECK(session.offset(0).z == 3);

  CHECK(session.loadProject(exploration, 41) && session.domain() == 41);  // a launch's own domain wins
  CHECK(session.loadProject(exploration, -1) && session.domain() == 42);
  CHECK(session.loadProject(control, -1) && session.domain() == 0);  // not this window's
  CHECK(session.loadProject(exploration));
  changes = 2;

  for (const QString& bad : {broken, folder.filePath("missing.toml")}) {
    CHECK(!session.loadProject(bad) && changes == 2 && session.message().contains(bad));
    CHECK(session.project() == "Explore" && session.domain() == 42 && session.offset(0).x == 1);
  }
  CHECK(session.loadProject(control) && session.message().isEmpty());

  // The menu: newest first, each once, and only projects that loaded.
  CHECK(session.recentProjects() == QStringList({"~/control.toml", "~/exploration.toml"}));
  session.openRecentProject(1);
  CHECK(session.project() == "Explore" && session.recentProjects() == QStringList({"~/exploration.toml", "~/control.toml"}));
  session.openRecentProject(1);
  CHECK(session.project() == "Control");
  const QString gone = write("gone.toml", "name = 'Gone'\n");
  CHECK(session.loadProject(gone) && session.recentProjects().size() == 3 && QFile::remove(gone));
  CHECK(session.loadProject(control) && session.recentProjects() == QStringList({"~/control.toml", "~/exploration.toml"}));

  session.setSource("mavlink");
  session.toggleRecording();
  CHECK(session.recording());
  CHECK(!session.loadProject(exploration) && session.project() == "Control" && session.recording());
  session.toggleRecording();
  CHECK(session.loadProject(exploration) && session.source() == "mavlink");

#ifdef FLIGHTDECK_ROS
  // The publisher is on the project's domain, and the shell's is another one.
  CHECK(argc == 2);
  const QString other = write("other.toml", "name = 'Other'\ndomain = 78\n");
  CHECK(session.loadProject(control));
  QProcess publisher;
  QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
  environment.insert("ROS_DOMAIN_ID", "78");
  publisher.setProcessEnvironment(environment);
  publisher.start(argv[1], QStringList());
  CHECK(publisher.waitForStarted());
  session.setSource("ros");
  QTest::qWait(3000);
  CHECK(session.vehicles().isEmpty());
  CHECK(session.loadProject(other));
  for (int i = 0; i < 100 && session.vehicles().isEmpty(); ++i) QTest::qWait(100);
  CHECK(!session.vehicles().isEmpty());
  CHECK(session.loadProject(control) && session.vehicles().isEmpty());  // the old data is gone
  publisher.terminate();
  CHECK(publisher.waitForFinished());
#endif
}
