#include "appconfiguration.h"
#include "appdata.h"
#include "noteformats.h"
#include "notelistmodel.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QAbstractItemModelTester>
#include <QDateTime>
#include <QDir>
#include <QObject>
#include <QStringList>
#include <QTest>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace {

QStringList pathsOf(const NoteListModel &model) {
  return columnOf(model, NoteListModel::PathRole);
}

} // namespace

class tst_NoteListModel : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void folderChangeDuringALoadShowsTheNewFolder();
  void pinnedNoteStaysFirstAfterASortChange();
  void otherExtensionsShowOnlyWithTheItemOn();
  void refreshFindsAFileFromOutside();
  void listIsEmptyWithoutARepository();
};

void tst_NoteListModel::folderChangeDuringALoadShowsTheNewFolder() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"Old/a.md"_s, "# A"));
  QVERIFY(data.put(*repository, u"New/b.md"_s, "# B"));
  Workspace workspace(data.path(), noteFormats(), thursdayMorning);
  AppConfiguration configuration(data.configurationPath());
  NoteListModel model;
  const QAbstractItemModelTester tester(&model);
  model.setConfiguration(&configuration);
  model.setWorkspace(&workspace);
  QTRY_COMPARE(pathsOf(model), (QStringList{u"New"_s, u"Old"_s}));

  QStringList shown;
  const auto record = [&model, &shown] { shown += pathsOf(model); };
  connect(&model, &NoteListModel::modelReset, &model, record);
  connect(&model, &NoteListModel::rowsInserted, &model, record);
  workspace.setFolder(u"Old"_s);
  workspace.setFolder(u"New"_s);

  QTRY_COMPARE(pathsOf(model), QStringList{u"New/b.md"_s});
  QVERIFY2(!shown.contains(u"Old/a.md"_s), qPrintable(shown.join(u", "_s)));
}

void tst_NoteListModel::pinnedNoteStaysFirstAfterASortChange() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QDateTime start = thursdayMorning();
  QVERIFY(data.put(*repository, u"zebra.md"_s, "---\npin: true\n---\n# Zebra\n",
                   start));
  QVERIFY(data.put(*repository, u"apple.md"_s, "# Apple\n", start.addDays(1)));
  QVERIFY(data.put(*repository, u"mango.md"_s, "# Mango\n", start.addDays(2)));
  QVERIFY(data.put(*repository, u"Folder/inner.md"_s, "# Inner\n"));
  Workspace workspace(data.path(), noteFormats(), thursdayMorning);
  AppConfiguration configuration(data.configurationPath());
  NoteListModel model;
  const QAbstractItemModelTester tester(&model);
  model.setConfiguration(&configuration);
  model.setWorkspace(&workspace);
  QTRY_COMPARE(pathsOf(model), (QStringList{u"Folder"_s, u"zebra.md"_s,
                                            u"mango.md"_s, u"apple.md"_s}));

  configuration.setSortKey(AppConfiguration::SortKey::Title);
  configuration.setSortDescending(false);

  QTRY_COMPARE(pathsOf(model), (QStringList{u"Folder"_s, u"zebra.md"_s,
                                            u"apple.md"_s, u"mango.md"_s}));
}

void tst_NoteListModel::otherExtensionsShowOnlyWithTheItemOn() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"note.md"_s, "# Note\n"));
  QVERIFY(data.put(*repository, u"paper.pdf"_s, "%PDF-1.7\n"));
  Workspace workspace(data.path(), noteFormats(), thursdayMorning);
  AppConfiguration configuration(data.configurationPath());
  NoteListModel model;
  const QAbstractItemModelTester tester(&model);
  model.setConfiguration(&configuration);
  model.setWorkspace(&workspace);
  QTRY_COMPARE(pathsOf(model), QStringList{u"note.md"_s});

  configuration.setShowsOtherFiles(true);

  QTRY_COMPARE(pathsOf(model), (QStringList{u"note.md"_s, u"paper.pdf"_s}));
}

void tst_NoteListModel::refreshFindsAFileFromOutside() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QDateTime start = thursdayMorning();
  QVERIFY(data.put(*repository, u"first.md"_s, "# First\n", start));
  Workspace workspace(data.path(), noteFormats(), thursdayMorning);
  AppConfiguration configuration(data.configurationPath());
  NoteListModel model;
  const QAbstractItemModelTester tester(&model);
  model.setConfiguration(&configuration);
  model.setWorkspace(&workspace);
  QTRY_COMPARE(pathsOf(model), QStringList{u"first.md"_s});

  QVERIFY(
      data.put(*repository, u"second.md"_s, "# Second\n", start.addDays(1)));
  workspace.refresh();

  QTRY_COMPARE(pathsOf(model), (QStringList{u"second.md"_s, u"first.md"_s}));
}

void tst_NoteListModel::listIsEmptyWithoutARepository() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  const auto archive = data.addRepository(u"Archive"_s);
  QVERIFY2(archive, errorOf(archive).constData());
  QVERIFY(data.put(*notes, u"a.md"_s, "# A\n"));
  Workspace workspace(data.path(), noteFormats(), thursdayMorning);
  AppConfiguration configuration(data.configurationPath());
  NoteListModel model;
  const QAbstractItemModelTester tester(&model);
  model.setConfiguration(&configuration);
  model.setWorkspace(&workspace);
  QTRY_COMPARE(pathsOf(model), QStringList{u"a.md"_s});
  QVERIFY(QDir(data.filePath(*archive, QString())).removeRecursively());

  workspace.setRepositoryId(archive->id.toString(QUuid::WithoutBraces));

  QTRY_VERIFY(workspace.repositoryId().isEmpty());
  QCOMPARE(model.rowCount(), 0);
}

QTEST_GUILESS_MAIN(tst_NoteListModel)
#include "tst_notelistmodel.moc"
