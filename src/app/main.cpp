#include "gitlibrary.h"

#include <QApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>

using namespace Qt::StringLiterals;

int main(int argc, char *argv[]) {
  const GitLibrary gitLibrary;
  const QApplication app(argc, argv);
  QCoreApplication::setApplicationName(u"QtZettel"_s);
  QQuickStyle::setStyle(u"QtUiLib"_s);
  QQmlApplicationEngine engine;
  QObject::connect(
      &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
      [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
  engine.loadFromModule(u"QtZettel"_s, u"Main"_s);
  return QApplication::exec();
}
