#include "appconfiguration.h"
#include "appdata.h"
#include "formatregistry.h"
#include "formatviews.h"
#include "markdownformat.h"
#include "noteformats.h"
#include "notelistmodel.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QAbstractItemModelTester>
#include <QDateTime>
#include <QDir>
#include <QObject>
#include <QSignalSpy>
#include <QStringList>
#include <QTest>
#include <QUrl>

#include <memory>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {

QStringList pathsOf(const NoteListModel &model) {
  return columnOf(model, NoteListModel::PathRole);
}

// Markdown, and the format "table" of the files .csv, which is no note.
const FormatRegistry &tableFormats() {
  static const FormatRegistry formats = [] {
    FormatRegistry made;
    // Two formats with their own IDs and extensions: nothing refuses them.
    std::ignore = made.add(std::make_unique<MarkdownFormat>());
    std::ignore = made.add(
        std::make_unique<TestFormat>(u"table"_s, QStringList{u"csv"_s}));
    return made;
  }();
  return formats;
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
  void listShowsEachFormatWithItsIcon();
  void pinOfATableIsNotActive();
  void autosaveKeepsThePlaceOfTheList();
  void titleChangeMovesTheRow();
  void folderChangeBeforeASaveResetsTheList();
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

void tst_NoteListModel::listShowsEachFormatWithItsIcon() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QDateTime start = thursdayMorning();
  QVERIFY(
      data.put(*repository, u"a note.md"_s, "# A note\n", start.addDays(1)));
  QVERIFY(data.put(*repository, u"data.csv"_s, "a,b\n1,2\n", start));
  Workspace workspace(data.path(), tableFormats(), thursdayMorning);
  AppConfiguration configuration(data.configurationPath());
  FormatViews views;
  const QUrl noteIcon(u"qrc:/note.svg"_s);
  const QUrl tableIcon(u"qrc:/table.svg"_s);
  QVERIFY(views.add({.formatId = MarkdownFormat().id(),
                     .icon = noteIcon,
                     .view = QUrl(u"qrc:/NoteView.qml"_s),
                     .panels = {},
                     .configuration = {},
                     .newLabel = {}}));
  QVERIFY(views.add({.formatId = u"table"_s,
                     .icon = tableIcon,
                     .view = QUrl(u"qrc:/TableView.qml"_s),
                     .panels = {},
                     .configuration = {},
                     .newLabel = {}}));
  NoteListModel model;
  const QAbstractItemModelTester tester(&model);
  model.setConfiguration(&configuration);
  model.setFormats(&views);
  model.setWorkspace(&workspace);

  QTRY_COMPARE(pathsOf(model), (QStringList{u"a note.md"_s, u"data.csv"_s}));

  QCOMPARE(columnOf(model, NoteListModel::FormatIconRole),
           (QStringList{noteIcon.toString(), tableIcon.toString()}));
}

void tst_NoteListModel::pinOfATableIsNotActive() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  const QDateTime start = thursdayMorning();
  QVERIFY(
      data.put(*repository, u"a note.md"_s, "# A note\n", start.addDays(1)));
  QVERIFY(data.put(*repository, u"data.csv"_s, "a,b\n1,2\n", start));
  Workspace workspace(data.path(), tableFormats(), thursdayMorning);
  AppConfiguration configuration(data.configurationPath());
  NoteListModel model;
  const QAbstractItemModelTester tester(&model);
  model.setConfiguration(&configuration);
  model.setWorkspace(&workspace);
  QTRY_COMPARE(pathsOf(model), (QStringList{u"a note.md"_s, u"data.csv"_s}));

  model.toggleSelected(1);

  QCOMPARE(columnOf(model, NoteListModel::IsNoteRole),
           (QStringList{u"true"_s, u"false"_s}));
  QVERIFY(!model.selectionHasNote());
}

void tst_NoteListModel::autosaveKeepsThePlaceOfTheList() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# A\n\nFirst words\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# B\n\nFirst words\n"));
  Workspace workspace(data.path(), noteFormats(), thursdayMorning);
  AppConfiguration configuration(data.configurationPath());
  configuration.setSortKey(AppConfiguration::SortKey::Title);
  configuration.setSortDescending(false);
  NoteListModel model;
  const QAbstractItemModelTester tester(&model);
  model.setConfiguration(&configuration);
  model.setWorkspace(&workspace);
  QTRY_COMPARE(pathsOf(model), (QStringList{u"a.md"_s, u"b.md"_s}));
  const QSignalSpy resets(&model, &NoteListModel::modelReset);

  std::ignore = saveDocument(workspace, u"b.md"_s, "# B\n\nSecond words\n");

  QTRY_COMPARE(columnOf(model, NoteListModel::PreviewRole).value(1),
               u"Second words"_s);
  QCOMPARE(resets.count(), 0);
}

void tst_NoteListModel::titleChangeMovesTheRow() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto repository = data.addRepository(u"Notes"_s);
  QVERIFY2(repository, errorOf(repository).constData());
  QVERIFY(data.put(*repository, u"a.md"_s, "# Apple\n"));
  QVERIFY(data.put(*repository, u"b.md"_s, "# Banana\n"));
  QVERIFY(data.put(*repository, u"c.md"_s, "# Cherry\n"));
  Workspace workspace(data.path(), noteFormats(), thursdayMorning);
  AppConfiguration configuration(data.configurationPath());
  configuration.setSortKey(AppConfiguration::SortKey::Title);
  configuration.setSortDescending(false);
  NoteListModel model;
  const QAbstractItemModelTester tester(&model);
  model.setConfiguration(&configuration);
  model.setWorkspace(&workspace);
  QTRY_COMPARE(pathsOf(model), (QStringList{u"a.md"_s, u"b.md"_s, u"c.md"_s}));

  std::ignore = saveDocument(workspace, u"a.md"_s, "# Zebra\n");

  QTRY_COMPARE(pathsOf(model), (QStringList{u"b.md"_s, u"c.md"_s, u"a.md"_s}));
  QCOMPARE(columnOf(model, NoteListModel::TitleRole).value(2), u"Zebra"_s);
}

void tst_NoteListModel::folderChangeBeforeASaveResetsTheList() {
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
  const QSignalSpy resets(&model, &NoteListModel::modelReset);

  workspace.setFolder(u"Old"_s);
  // A save that the worker answers after the list of the new folder.
  Q_EMIT workspace.documentsChanged({u"Old/a.md"_s});

  QTRY_COMPARE(pathsOf(model), QStringList{u"Old/a.md"_s});
  QCOMPARE(resets.count(), 1);
}

QTEST_GUILESS_MAIN(tst_NoteListModel)
#include "tst_notelistmodel.moc"
