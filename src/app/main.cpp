#include "appconfiguration.h"
#include "gitlibrary.h"
#include "workspace.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QVariant>

using namespace Qt::StringLiterals;

// The QVariantMap of the initial properties throws only when memory runs out.
// NOLINTNEXTLINE(bugprone-exception-escape)
int main(int argc, char *argv[]) {
  const GitLibrary gitLibrary;
  const QApplication app(argc, argv);
  QCoreApplication::setApplicationName(u"QtZettel"_s);
  QQuickStyle::setStyle(u"QtUiLib"_s);
  Workspace workspace(
      QStandardPaths::writableLocation(QStandardPaths::AppDataLocation),
      [] { return QDateTime::currentDateTime(); });
  AppConfiguration configuration(
      QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
          .filePath(u"QtZettel.ini"_s));
  // The window goes before the objects that it shows.
  QQmlApplicationEngine engine;
  QObject::connect(
      &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
      [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
  engine.setInitialProperties(
      {{u"workspace"_s, QVariant::fromValue(&workspace)},
       {u"configuration"_s, QVariant::fromValue(&configuration)}});
  engine.loadFromModule(u"QtZettel"_s, u"Main"_s);
  return QApplication::exec();
}
