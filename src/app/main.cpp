#include "appconfiguration.h"
#include "formatregistry.h"
#include "formats.h"
#include "formatviews.h"
#include "githubclient.h"
#include "githubcontroller.h"
#include "gitlibrary.h"
#include "secretstore.h"
#include "synccontroller.h"
#include "syncservice.h"
#include "timer.h"
#include "workspace.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QImageReader>
#include <QNetworkAccessManager>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QVariant>
#include <QtLogging>

using namespace Qt::StringLiterals;

// The QVariantMap of the initial properties throws only when memory runs out.
// NOLINTNEXTLINE(bugprone-exception-escape)
int main(int argc, char *argv[]) {
  const GitLibrary gitLibrary;
  const QApplication app(argc, argv);
  QCoreApplication::setApplicationName(u"QtZettel"_s);
  QQuickStyle::setStyle(u"QtUiLib"_s);
#ifndef Q_OS_ANDROID
  // README.md, "Images": the PNG reader decodes the full image first.
  constexpr int imageLimitMegabytes = 512;
  QImageReader::setAllocationLimit(imageLimitMegabytes);
#endif
  const QString dataFolder =
      QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  const Clock clock = [] { return QDateTime::currentDateTime(); };
  FormatRegistry formats;
  FormatViews views;
  if (const auto added = addFormats(formats, views); !added) {
    qCritical().noquote() << added.error();
    return 1;
  }
  Workspace workspace(dataFolder, formats, clock);
  workspace.setViews(&views);
  KeychainStore secrets(u"QtZettel"_s);
  SyncService service({.dataFolder = dataFolder,
                       .host = &workspace,
                       .secrets = &secrets,
                       .clock = clock,
                       .timers = makeQtTimer,
                       .progress = {},
                       .formats = &formats});
  SyncController sync(&workspace, &service, &secrets);
  AppConfiguration configuration(
      QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
          .filePath(u"QtZettel.ini"_s));
  QNetworkAccessManager network;
  GitHubController github({.workspace = &workspace,
                           .service = &service,
                           .sync = &sync,
                           .secrets = &secrets,
                           .configuration = &configuration,
                           .client = GitHubClient(&network)});
  // The window goes before the objects that it shows.
  QQmlApplicationEngine engine;
  QObject::connect(
      &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
      [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
  engine.setInitialProperties(
      {{u"workspace"_s, QVariant::fromValue(&workspace)},
       {u"configuration"_s, QVariant::fromValue(&configuration)},
       {u"formats"_s, QVariant::fromValue(&views)},
       {u"sync"_s, QVariant::fromValue(&sync)},
       {u"github"_s, QVariant::fromValue(&github)}});
  engine.loadFromModule(u"QtZettel"_s, u"Main"_s);
  return QApplication::exec();
}
