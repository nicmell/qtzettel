#include "appconfiguration.h"
#include "appdata.h"
#include "apppaths.h"
#include "notelistmodel.h"
#include "repositoryconfig.h"
#include "repositoryeditor.h"
#include "repositorylistmodel.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QAbstractItemModelTester>
#include <QDir>
#include <QObject>
#include <QSignalSpy>
#include <QStringList>
#include <QTest>
#include <QUrl>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace {

QString idOf(const Repository &repository) {
  return repository.id.toString(QUuid::WithoutBraces);
}

QStringList titlesOf(const QList<Repository> &repositories) {
  QStringList titles;
  titles.reserve(repositories.size());
  for (const Repository &repository : repositories) {
    titles.append(repository.title);
  }
  return titles;
}

} // namespace

class tst_RepositoryListModel : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void hiddenRepositoryLeavesTheSwitcher();
  void formRefusesATitleThatExists();
  void formWritesTheConfigurationOfTheRepository();
  void switchOfRepositoryResetsTheFolder();
};

void tst_RepositoryListModel::hiddenRepositoryLeavesTheSwitcher() {
  const AppData data;
  QVERIFY(data.isValid());
  QVERIFY(data.addRepository(u"Notes"_s));
  QVERIFY(data.addRepository(u"Archive"_s));
  Workspace workspace(data.path(), thursdayMorning);
  RepositoryListModel all;
  RepositoryListModel switcher;
  const QAbstractItemModelTester tester(&switcher);
  all.setWorkspace(&workspace);
  switcher.setIncludesHidden(false);
  switcher.setWorkspace(&workspace);
  QTRY_COMPARE(columnOf(switcher, RepositoryListModel::TitleRole),
               (QStringList{u"Notes"_s, u"Archive"_s}));

  all.setHidden(1, true);

  QTRY_COMPARE(columnOf(switcher, RepositoryListModel::TitleRole),
               QStringList{u"Notes"_s});
  QCOMPARE(columnOf(all, RepositoryListModel::TitleRole),
           (QStringList{u"Notes"_s, u"Archive"_s}));
}

void tst_RepositoryListModel::formRefusesATitleThatExists() {
  const AppData data;
  QVERIFY(data.isValid());
  QVERIFY(data.addRepository(u"Notes"_s));
  const auto archive = data.addRepository(u"Archive"_s);
  QVERIFY2(archive, errorOf(archive).constData());
  Workspace workspace(data.path(), thursdayMorning);
  QTRY_VERIFY(!workspace.repositoryId().isEmpty());
  RepositoryEditor form;
  QSignalSpy saved(&form, &RepositoryEditor::saved);
  QSignalSpy failed(&form, &RepositoryEditor::failed);
  form.setWorkspace(&workspace);
  form.setRepositoryId(idOf(*archive));
  QTRY_COMPARE(form.title(), u"Archive"_s);

  form.setTitle(u"notes"_s);
  form.save();

  QTRY_COMPARE(failed.count(), 1);
  QCOMPARE(saved.count(), 0);
  QCOMPARE(titlesOf(workspace.repositories()),
           (QStringList{u"Notes"_s, u"Archive"_s}));
}

void tst_RepositoryListModel::formWritesTheConfigurationOfTheRepository() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  Workspace workspace(data.path(), thursdayMorning);
  QTRY_VERIFY(!workspace.repositoryId().isEmpty());
  RepositoryEditor form;
  QSignalSpy saved(&form, &RepositoryEditor::saved);
  form.setWorkspace(&workspace);
  form.setRepositoryId(idOf(*notes));
  QTRY_COMPARE(form.title(), u"Notes"_s);

  form.setExcludedPaths(u"/Archive/*\n/Drafts/*"_s);
  form.save();

  QTRY_COMPARE(saved.count(), 1);
  const auto config = RepositoryConfig::load(QUrl::fromLocalFile(
      QDir(data.path()).filePath(AppPaths::repository(notes->id))));
  QVERIFY2(config, errorOf(config).constData());
  QCOMPARE(config->excludedPaths(),
           (QStringList{u"/Archive/*"_s, u"/Drafts/*"_s}));
}

void tst_RepositoryListModel::switchOfRepositoryResetsTheFolder() {
  const AppData data;
  QVERIFY(data.isValid());
  const auto notes = data.addRepository(u"Notes"_s);
  QVERIFY2(notes, errorOf(notes).constData());
  const auto archive = data.addRepository(u"Archive"_s);
  QVERIFY2(archive, errorOf(archive).constData());
  QVERIFY(data.put(*notes, u"Projects/plan.md"_s, "# Plan\n"));
  QVERIFY(data.put(*archive, u"old.md"_s, "# Old\n"));
  Workspace workspace(data.path(), thursdayMorning);
  AppConfiguration configuration(data.configurationPath());
  NoteListModel list;
  list.setConfiguration(&configuration);
  list.setWorkspace(&workspace);
  RepositoryListModel repositories;
  repositories.setWorkspace(&workspace);
  QTRY_COMPARE(columnOf(list, NoteListModel::PathRole),
               QStringList{u"Projects"_s});
  workspace.setFolder(u"Projects"_s);
  QTRY_COMPARE(columnOf(list, NoteListModel::PathRole),
               QStringList{u"Projects/plan.md"_s});

  repositories.open(1);

  QTRY_COMPARE(workspace.repositoryId(), idOf(*archive));
  QCOMPARE(workspace.folder(), QString());
  QTRY_COMPARE(columnOf(list, NoteListModel::PathRole),
               QStringList{u"old.md"_s});
}

QTEST_GUILESS_MAIN(tst_RepositoryListModel)
#include "tst_repositorylistmodel.moc"
