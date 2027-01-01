#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuick3D>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QTimer>

#include <csignal>
#include <cstdio>

#include "remote.hpp"
#include "session.hpp"

int main(int argc, char** argv) {
  QCoreApplication::setApplicationName("FlightDeck");
  QCoreApplication::setApplicationVersion(FLIGHTDECK_VERSION);

  QCommandLineParser parser;
  parser.setApplicationDescription("Read-only flight telemetry for robotics researchers.");
  parser.addHelpOption();
  parser.addVersionOption();
  parser.addPositionalArgument("files", "Recordings to open: .mcap, a rosbag2 directory, .ulg or .tlog", "[files...]");
  const QCommandLineOption demo("demo", "Show a simulated flight.");
  const QCommandLineOption mavlink("mavlink", "Listen for MAVLink on this UDP port instead of ROS 2.", "port");
  const QCommandLineOption config("config", "Project settings, TOML or JSON. Default: flightdeck.toml in this folder.", "file");
  const QCommandLineOption project("project", "Switch the open window to the flightdeck.toml in this folder, or open one.", "folder");
  QCommandLineOption grab("screenshot", "Save the window and quit.", "file");
  QCommandLineOption delay("screenshot-delay", "Seconds before the screenshot.", "seconds", "3");
  QCommandLineOption page("page", "Page to start on: flight or compare.", "name", "flight");
  grab.setFlags(QCommandLineOption::HiddenFromHelp);
  delay.setFlags(QCommandLineOption::HiddenFromHelp);
  page.setFlags(QCommandLineOption::HiddenFromHelp);
  parser.addOptions({demo, mavlink, config, project, grab, delay, page});

  // Help and version must also work without a display, which QGuiApplication needs.
  parser.parse(QStringList(argv, argv + argc));
  if (parser.isSet("help") || parser.isSet("help-all") || parser.isSet("version")) {
    QCoreApplication console(argc, argv);
    parser.process(console);  // prints and exits
  }

  // Switching the open window needs no display either.
  QString projectFile;
  int launchDomain = -1;
  if (parser.isSet(project)) {
    QCoreApplication console(argc, argv);
    parser.process(console);  // exits on an unknown option
    const auto refuse = [](const QString& why) {
      std::fprintf(stderr, "%s\n", qPrintable(why));
      return 2;
    };
    if (parser.isSet(config) || parser.isSet(demo) || parser.isSet(mavlink) || !parser.positionalArguments().isEmpty())
      return refuse("--project cannot be combined with --config, --demo, --mavlink or files");
    const QFileInfo file(parser.value(project) + "/flightdeck.toml");
    projectFile = QDir::cleanPath(file.absoluteFilePath());
    if (!file.isFile()) return refuse("There is no project file " + projectFile);
    bool set = false;
    launchDomain = qEnvironmentVariableIntValue("ROS_DOMAIN_ID", &set);
    if (!set) launchDomain = -1;
    qunsetenv("ROS_DOMAIN_ID");  // it belongs to this launch, not to what a new window shows later
    if (const auto reply = askOpenWindow({{"do", "project"}, {"path", projectFile}, {"domain", launchDomain}})) {
      const QString error = (*reply)["error"].toString(), warning = (*reply)["message"].toString();
      if (!error.isEmpty() || !warning.isEmpty()) refuse(error.isEmpty() ? warning : error);
      return error.isEmpty() ? 0 : 1;
    }
  }

  QGuiApplication app(argc, argv);
  app.setDesktopFileName("flightdeck");
  app.setWindowIcon(QIcon(":/qt/qml/FlightDeck/packaging/flightdeck.svg"));
  parser.process(app);

  Options options;
#ifdef FLIGHTDECK_ROS
  options.source = "ros";
#else
  options.source = "mavlink";
#endif
  if (parser.isSet(mavlink)) {
    bool ok = false;
    options.source = "mavlink";
    options.mavlinkPort = parser.value(mavlink).toInt(&ok);
    if (!ok || options.mavlinkPort < 1 || options.mavlinkPort > 65535) {
      qCritical("--mavlink needs a UDP port, for example --mavlink 14550");
      return 2;
    }
  }
  if (parser.isSet(demo)) options.source = "demo";
  options.config = parser.value(config);
  if (!parser.isSet(config) && projectFile.isEmpty() && QFile::exists("flightdeck.toml")) options.config = "flightdeck.toml";
  options.files = parser.positionalArguments();

  QQuickStyle::setStyle("Basic");
  QSurfaceFormat::setDefaultFormat(QQuick3D::idealSurfaceFormat());

  // Quit through the event loop on Ctrl+C, so that a recording is closed properly.
  static volatile std::sig_atomic_t interrupted = 0;
  std::signal(SIGINT, [](int) { interrupted = 1; });
  std::signal(SIGTERM, [](int) { interrupted = 1; });
  QTimer watch;
  QObject::connect(&watch, &QTimer::timeout, &app, [] { if (interrupted) QCoreApplication::quit(); });
  watch.start(100);

  Session session(options);
  if (!projectFile.isEmpty()) session.loadProject(projectFile, launchDomain);
  QQmlApplicationEngine engine;
  engine.addImportPath("qrc:/qt/qml");
  engine.load(QUrl("qrc:/qt/qml/FlightDeck/qml/Main.qml"));
  if (engine.rootObjects().isEmpty()) return 1;
  Remote remote(session, *qobject_cast<QQuickWindow*>(engine.rootObjects().first()));

  if (parser.value(page) == "compare")
    QTimer::singleShot(1000, &app, [&] { engine.rootObjects().first()->setProperty("page", 1); });
  if (parser.isSet(grab))
    QTimer::singleShot(int(parser.value(delay).toDouble() * 1000), &app, [&] {
      auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
      QCoreApplication::exit(window->grabWindow().save(parser.value(grab)) ? 0 : 1);
    });
  return app.exec();
}
