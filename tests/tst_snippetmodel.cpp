#include "appdata.h"
#include "noteformats.h"
#include "snippetmodel.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QMetaObject>
#include <QObject>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

namespace {

// Waits until the worker did each task that came before this call, and the
// main thread took their answers.
bool workerIsIdle(Workspace &workspace) {
  const auto done = std::make_shared<bool>(false);
  workspace.runOnWorker([done] {
    QMetaObject::invokeMethod(
        QCoreApplication::instance(), [done] { *done = true; },
        Qt::QueuedConnection);
  });
  return QTest::qWaitFor([&done] { return *done; });
}

} // namespace

class tst_SnippetModel : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void failedLoadKeepsTheFile_data();
  void failedLoadKeepsTheFile();
};

void tst_SnippetModel::init() { QTest::failOnWarning(); }

void tst_SnippetModel::failedLoadKeepsTheFile_data() {
  QTest::addColumn<QByteArray>("bytes");
  QTest::newRow("invalid JSON") << R"({"snippets": [)"_ba;
  QTest::newRow("a list for a root") << R"([{"name": "date"}])"_ba;
}

void tst_SnippetModel::failedLoadKeepsTheFile() {
  QFETCH(QByteArray, bytes);
  const AppData data;
  QVERIFY(data.isValid());
  const QString file = QDir(data.path()).filePath(u"snippets.json"_s);
  QVERIFY(writeFile(file, bytes));
  Workspace workspace(data.path(), noteFormats(), thursdayMorning);
  SnippetModel snippets;
  QSignalSpy failures(&snippets, &SnippetModel::failed);
  snippets.setWorkspace(&workspace);
  QTRY_COMPARE(failures.count(), 1);

  snippets.add(u"sign"_s, u"Nick"_s);

  QVERIFY(workerIsIdle(workspace));
  QCOMPARE(contentOf(file), bytes);
}

QTEST_GUILESS_MAIN(tst_SnippetModel)
#include "tst_snippetmodel.moc"
