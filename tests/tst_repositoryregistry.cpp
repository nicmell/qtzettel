#include "apppaths.h"
#include "repositoryregistry.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <expected>

using namespace Qt::StringLiterals;

namespace {

template <typename T>
QByteArray errorOf(const std::expected<T, QString> &result) {
  return result ? QByteArray() : result.error().toUtf8();
}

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

bool writeFile(const QString &path, QByteArrayView bytes) {
  QFile file(path);
  return file.open(QIODevice::WriteOnly) &&
         file.write(bytes.data(), bytes.size()) == bytes.size();
}

} // namespace

class tst_RepositoryRegistry : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void createRefusesATitleThatExists();
  void orderAndHiddenFlagSurviveAReload();
  void createAtOnceGivesAFreeTitle();
  void firstStartMakesARepositoryWithAnIntroductionNote();
  void renameKeepsTheFolder();
  void removeLeavesTheOtherRepositories();
};

void tst_RepositoryRegistry::init() { QTest::failOnWarning(); }

void tst_RepositoryRegistry::createRefusesATitleThatExists() {
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  auto registry = RepositoryRegistry::load(AppPaths(data.path()));
  QVERIFY2(registry, errorOf(registry).constData());
  const auto work = registry->create(u"Work"_s);
  QVERIFY2(work, errorOf(work).constData());

  QVERIFY(!registry->create(u"work"_s));
  QCOMPARE(titles(*registry), QStringList{u"Work"_s});
}

void tst_RepositoryRegistry::orderAndHiddenFlagSurviveAReload() {
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  const AppPaths paths(data.path());
  auto registry = RepositoryRegistry::load(paths);
  QVERIFY2(registry, errorOf(registry).constData());
  const auto first = registry->create(u"A"_s);
  const auto second = registry->create(u"B"_s);
  const auto third = registry->create(u"C"_s);
  QVERIFY(first && second && third);
  QVERIFY(registry->reorder({third->id, first->id, second->id}));
  QVERIFY(registry->setHidden(first->id, true));

  const auto reloaded = RepositoryRegistry::load(paths);
  QVERIFY2(reloaded, errorOf(reloaded).constData());
  QCOMPARE(titles(*reloaded), (QStringList{u"C"_s, u"A"_s, u"B"_s}));
  QVERIFY(!reloaded->repositories().at(0).hidden);
  QVERIFY(reloaded->repositories().at(1).hidden);
  QVERIFY(!reloaded->repositories().at(2).hidden);
}

void tst_RepositoryRegistry::createAtOnceGivesAFreeTitle() {
  const QTemporaryDir data;
  QVERIFY(data.isValid());
  auto registry = RepositoryRegistry::load(AppPaths(data.path()));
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
  auto registry = RepositoryRegistry::load(AppPaths(data.path()));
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
  auto registry = RepositoryRegistry::load(AppPaths(data.path()));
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
  auto registry = RepositoryRegistry::load(AppPaths(data.path()));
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

QTEST_GUILESS_MAIN(tst_RepositoryRegistry)
#include "tst_repositoryregistry.moc"
