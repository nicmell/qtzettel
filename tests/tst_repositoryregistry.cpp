#include "apppaths.h"
#include "noteformats.h"
#include "repositoryregistry.h"
#include "testhelpers.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {

QStringList titles(const RepositoryRegistry &registry) {
  QStringList list;
  list.reserve(registry.repositories().size());
  for (const Repository &repository : registry.repositories()) {
    list.append(repository.title);
  }
  return list;
}

QString folderOf(const QTemporaryDir &data, QUuid id) {
  return QDir(data.path()).filePath(AppPaths::repository(id));
}

} // namespace

class tst_RepositoryRegistry : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void createRefusesATitleThatExists_data();
  void createRefusesATitleThatExists();
  void orderAndHiddenFlagSurviveAReload();
  void createAtOnceGivesAFreeTitle();
  void firstStartMakesARepositoryWithAnIntroductionNote();
  void renameKeepsTheFolder();
  void removeLeavesTheOtherRepositories();
  void loadRefusesAListOfAnotherShape_data();
  void loadRefusesAListOfAnotherShape();
  void loadRefusesAListThatContradictsItself_data();
  void loadRefusesAListThatContradictsItself();
  void extensionOutsideTheNoteExtensionsIsRefused_data();
  void extensionOutsideTheNoteExtensionsIsRefused();
  void loadedExtensionOutsideTheNoteExtensionsBecomesMd();
};

void tst_RepositoryRegistry::init() { QTest::failOnWarning(); }

void tst_RepositoryRegistry::createRefusesATitleThatExists_data() {
  QTest::addColumn<QString>("existing");
  QTest::addColumn<QString>("typed");
  QTest::newRow("other letter case") << u"Work"_s << u"work"_s;
  QTest::newRow("other Unicode form") << u"Caf\u00e9"_s << u"Cafe\u0301"_s;
}

void tst_RepositoryRegistry::createRefusesATitleThatExists() {
  QFETCH(QString, existing);
  QFETCH(QString, typed);
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  auto registry =
      RepositoryRegistry::load(AppPaths(data.path()), noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());
  const auto first = registry->create(existing);
  QVERIFY2(first, errorOf(first).constData());

  QVERIFY(!registry->create(typed));
  QCOMPARE(titles(*registry), QStringList{existing});
}

void tst_RepositoryRegistry::orderAndHiddenFlagSurviveAReload() {
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  const AppPaths paths(data.path());
  auto registry = RepositoryRegistry::load(paths, noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());
  const auto first = registry->create(u"A"_s);
  const auto second = registry->create(u"B"_s);
  const auto third = registry->create(u"C"_s);
  QVERIFY(first && second && third);
  QVERIFY(registry->reorder({third->id, first->id, second->id}));
  QVERIFY(registry->setHidden(first->id, true));

  const auto reloaded = RepositoryRegistry::load(paths, noteFormats());
  QVERIFY2(reloaded, errorOf(reloaded).constData());
  QCOMPARE(titles(*reloaded), (QStringList{u"C"_s, u"A"_s, u"B"_s}));
  QVERIFY(!reloaded->repositories().at(0).hidden);
  QVERIFY(reloaded->repositories().at(1).hidden);
  QVERIFY(!reloaded->repositories().at(2).hidden);
}

void tst_RepositoryRegistry::createAtOnceGivesAFreeTitle() {
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  auto registry =
      RepositoryRegistry::load(AppPaths(data.path()), noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());

  const auto first = registry->createAtOnce();
  const auto second = registry->createAtOnce();
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY2(second, errorOf(second).constData());
  QCOMPARE(first->title, u"Notes"_s);
  QCOMPARE(second->title, u"Notes 2"_s);
}

void tst_RepositoryRegistry::
    firstStartMakesARepositoryWithAnIntroductionNote() {
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  auto registry =
      RepositoryRegistry::load(AppPaths(data.path()), noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());

  const auto note = registry->makeFirstRepository();
  QVERIFY2(note, errorOf(note).constData());
  QCOMPARE(titles(*registry), QStringList{u"Notes"_s});
  QCOMPARE(note->repository, registry->repositories().constFirst().id);
  QFile file(QDir(folderOf(data, note->repository)).filePath(note->path));
  QVERIFY(file.open(QIODevice::ReadOnly));
  QVERIFY(!file.readAll().trimmed().isEmpty());
}

void tst_RepositoryRegistry::renameKeepsTheFolder() {
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  auto registry =
      RepositoryRegistry::load(AppPaths(data.path()), noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());
  const auto work = registry->create(u"Work"_s);
  QVERIFY2(work, errorOf(work).constData());
  const QString note = QDir(folderOf(data, work->id)).filePath(u"Plan.md"_s);
  QVERIFY(writeFile(note, "# Plan\n"));

  const auto renamed = registry->rename(work->id, u"Job"_s);
  QVERIFY2(renamed, errorOf(renamed).constData());
  QCOMPARE(titles(*registry), QStringList{u"Job"_s});
  QCOMPARE(registry->repositories().constFirst().id, work->id);
  QVERIFY(QFile::exists(note));
}

void tst_RepositoryRegistry::removeLeavesTheOtherRepositories() {
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  auto registry =
      RepositoryRegistry::load(AppPaths(data.path()), noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());
  const auto removed = registry->create(u"Old"_s);
  const auto kept = registry->create(u"Kept"_s);
  QVERIFY(removed && kept);
  const QString keptNote = QDir(folderOf(data, kept->id)).filePath(u"a.md"_s);
  QVERIFY(writeFile(keptNote, "kept\n"));
  QVERIFY(writeFile(QDir(folderOf(data, removed->id)).filePath(u"b.md"_s),
                    "removed\n"));

  const auto result = registry->remove(removed->id);
  QVERIFY2(result, errorOf(result).constData());
  QCOMPARE(titles(*registry), QStringList{u"Kept"_s});
  QVERIFY(!QFileInfo::exists(folderOf(data, removed->id)));
  QFile file(keptNote);
  QVERIFY(file.open(QIODevice::ReadOnly));
  QCOMPARE(file.readAll(), "kept\n"_ba);
}

void tst_RepositoryRegistry::loadRefusesAListOfAnotherShape_data() {
  QTest::addColumn<QByteArray>("json");
  QTest::newRow("not an object") << "[]"_ba;
  QTest::newRow("no list") << "{}"_ba;
  QTest::newRow("list that is not an array") << R"({"repositories": {}})"_ba;
}

void tst_RepositoryRegistry::loadRefusesAListOfAnotherShape() {
  QFETCH(QByteArray, json);
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  QVERIFY(writeFile(data.filePath(AppPaths::repositoryList()), json));

  QVERIFY(!RepositoryRegistry::load(AppPaths(data.path()), noteFormats()));
}

void tst_RepositoryRegistry::loadRefusesAListThatContradictsItself_data() {
  QTest::addColumn<QByteArray>("json");
  const QByteArray first =
      QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
  const QByteArray other =
      QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
  QTest::newRow("two repositories with one ID")
      << R"({"repositories": [{"id": ")" + first +
             R"(", "title": "A"}, {"id": ")" + first + R"(", "title": "B"}]})";
  QTest::newRow("start repository that is not in the list")
      << R"({"repositories": [{"id": ")" + first +
             R"(", "title": "A"}], "startRepository": ")" + other + R"("})";
}

void tst_RepositoryRegistry::loadRefusesAListThatContradictsItself() {
  QFETCH(QByteArray, json);
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  QVERIFY(writeFile(data.filePath(AppPaths::repositoryList()), json));

  QVERIFY(!RepositoryRegistry::load(AppPaths(data.path()), noteFormats()));
}

void tst_RepositoryRegistry::extensionOutsideTheNoteExtensionsIsRefused_data() {
  QTest::addColumn<QString>("extension");
  QTest::newRow("empty") << QString();
  QTest::newRow("not a note") << u"pdf"_s;
  QTest::newRow("separator") << u"md/x"_s;
}

void tst_RepositoryRegistry::extensionOutsideTheNoteExtensionsIsRefused() {
  QFETCH(QString, extension);
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  auto registry =
      RepositoryRegistry::load(AppPaths(data.path()), noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());
  const auto work = registry->create(u"Work"_s);
  QVERIFY2(work, errorOf(work).constData());
  RepositoryProperties properties;
  properties.extension = extension;

  QVERIFY(!registry->setProperties(work->id, properties));
  QCOMPARE(registry->repositories().constFirst().properties.extension, u"md"_s);
}

void tst_RepositoryRegistry::
    loadedExtensionOutsideTheNoteExtensionsBecomesMd() {
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  const QByteArray id = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
  QVERIFY(writeFile(data.filePath(AppPaths::repositoryList()),
                    R"({"repositories": [{"id": ")" + id +
                        R"(", "title": "Work", "extension": "pdf"}]})"));

  const auto registry =
      RepositoryRegistry::load(AppPaths(data.path()), noteFormats());
  QVERIFY2(registry, errorOf(registry).constData());
  QCOMPARE(registry->repositories().constFirst().properties.extension, u"md"_s);
}

QTEST_GUILESS_MAIN(tst_RepositoryRegistry)
#include "tst_repositoryregistry.moc"
