#include "apppaths.h"
#include "clock.h"
#include "recyclebin.h"
#include "testhelpers.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace {

// A data folder with one repository, and a clock that a test can move.
class DataFolder {
public:
  [[nodiscard]] bool makeRepository() const {
    return m_data.isValid() &&
           QDir(m_data.path()).mkpath(AppPaths::repository(m_repository));
  }
  [[nodiscard]] QString notePath(const QString &path) const {
    return m_data.filePath(AppPaths::repository(m_repository) + u'/' + path);
  }
  [[nodiscard]] QString trashPath() const {
    return m_data.filePath(AppPaths::trash(m_repository));
  }
  [[nodiscard]] bool put(const QString &path, QByteArrayView bytes) const {
    return writeFile(notePath(path), bytes);
  }
  [[nodiscard]] QByteArray contentOf(const QString &path) const {
    return ::contentOf(notePath(path));
  }
  void passDays(int days) { m_now = m_now.addDays(days); }
  RecycleBin bin(int expiryDays) {
    return {AppPaths(m_data.path()), m_repository, expiryDays,
            [this] { return m_now; }};
  }

private:
  QTemporaryDir m_data;
  QUuid m_repository = QUuid::createUuid();
  QDateTime m_now = thursdayMorning();
};

} // namespace

class tst_RecycleBin : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void restoreMakesTheMissingFolder();
  void zeroDaysKeepsAllItems();
  void itemsPastTheExpiryAreDeleted();
  void twoDeletedFilesWithTheSameNameBothRestore();
  void restoreDoesNotReplaceANewFile();
  void deleteOf1200FilesMovesAll();
  void deleteWithAnIndexThatCannotBeWrittenMovesNothing();
  void expiredItemThatCannotBeRemovedDoesNotFailADelete();
  void deleteRefusesAnIndexOfAnotherShape_data();
  void deleteRefusesAnIndexOfAnotherShape();
};

void tst_RecycleBin::init() { QTest::failOnWarning(); }

void tst_RecycleBin::restoreMakesTheMissingFolder() {
  DataFolder folder;
  QVERIFY(folder.makeRepository());
  QVERIFY(QDir().mkpath(folder.notePath(u"Projects"_s)));
  QVERIFY(folder.put(u"Projects/Ideas.md"_s, "ideas\n"));
  RecycleBin bin = folder.bin(7);
  const auto moved = bin.moveToBin({u"Projects/Ideas.md"_s});
  QVERIFY2(moved, errorOf(moved).constData());
  QVERIFY(QDir().rmdir(folder.notePath(u"Projects"_s)));
  const auto items = bin.items();
  QVERIFY2(items && items->size() == 1, errorOf(items).constData());

  const auto restored = bin.restore(items->constFirst().id);
  QVERIFY2(restored, errorOf(restored).constData());
  QCOMPARE(*restored, u"Projects/Ideas.md"_s);
  QCOMPARE(folder.contentOf(u"Projects/Ideas.md"_s), "ideas\n"_ba);
}

void tst_RecycleBin::zeroDaysKeepsAllItems() {
  DataFolder folder;
  QVERIFY(folder.makeRepository());
  QVERIFY(folder.put(u"Ideas.md"_s, "ideas\n"));
  RecycleBin bin = folder.bin(0);
  const auto moved = bin.moveToBin({u"Ideas.md"_s});
  QVERIFY2(moved, errorOf(moved).constData());

  folder.passDays(365);
  const auto expired = bin.deleteExpired();
  QVERIFY2(expired, errorOf(expired).constData());
  const auto items = bin.items();
  QVERIFY2(items, errorOf(items).constData());
  QCOMPARE(items->size(), qsizetype{1});
}

void tst_RecycleBin::itemsPastTheExpiryAreDeleted() {
  DataFolder folder;
  QVERIFY(folder.makeRepository());
  QVERIFY(folder.put(u"Old.md"_s, "old\n"));
  QVERIFY(folder.put(u"New.md"_s, "new\n"));
  RecycleBin bin = folder.bin(7);
  const auto first = bin.moveToBin({u"Old.md"_s});
  QVERIFY2(first, errorOf(first).constData());

  folder.passDays(8);
  const auto second = bin.moveToBin({u"New.md"_s});
  QVERIFY2(second, errorOf(second).constData());
  const auto expired = bin.deleteExpired();
  QVERIFY2(expired, errorOf(expired).constData());
  const auto items = bin.items();
  QVERIFY2(items && items->size() == 1, errorOf(items).constData());
  QCOMPARE(items->constFirst().path, u"New.md"_s);
  const QDir trash(folder.trashPath());
  QCOMPARE(trash.entryList(QDir::Dirs | QDir::NoDotAndDotDot),
           QStringList{items->constFirst().id.toString(QUuid::WithoutBraces)});
}

void tst_RecycleBin::twoDeletedFilesWithTheSameNameBothRestore() {
  DataFolder folder;
  QVERIFY(folder.makeRepository());
  RecycleBin bin = folder.bin(7);
  QVERIFY(folder.put(u"Ideas.md"_s, "first\n"));
  const auto first = bin.moveToBin({u"Ideas.md"_s});
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(folder.put(u"Ideas.md"_s, "second\n"));
  const auto second = bin.moveToBin({u"Ideas.md"_s});
  QVERIFY2(second, errorOf(second).constData());
  const auto items = bin.items();
  QVERIFY2(items && items->size() == 2, errorOf(items).constData());

  const auto one = bin.restore(items->at(0).id);
  const auto two = bin.restore(items->at(1).id);
  QVERIFY2(one, errorOf(one).constData());
  QVERIFY2(two, errorOf(two).constData());
  QCOMPARE((QSet<QByteArray>{folder.contentOf(*one), folder.contentOf(*two)}),
           (QSet<QByteArray>{"first\n"_ba, "second\n"_ba}));
}

void tst_RecycleBin::restoreDoesNotReplaceANewFile() {
  DataFolder folder;
  QVERIFY(folder.makeRepository());
  QVERIFY(folder.put(u"Ideas.md"_s, "deleted\n"));
  RecycleBin bin = folder.bin(7);
  const auto moved = bin.moveToBin({u"Ideas.md"_s});
  QVERIFY2(moved, errorOf(moved).constData());
  QVERIFY(folder.put(u"Ideas.md"_s, "new\n"));
  const auto items = bin.items();
  QVERIFY2(items && items->size() == 1, errorOf(items).constData());

  const auto restored = bin.restore(items->constFirst().id);
  QVERIFY2(restored, errorOf(restored).constData());
  QCOMPARE(*restored, u"Ideas 2.md"_s);
  QCOMPARE(folder.contentOf(u"Ideas.md"_s), "new\n"_ba);
  QCOMPARE(folder.contentOf(u"Ideas 2.md"_s), "deleted\n"_ba);
}

void tst_RecycleBin::deleteOf1200FilesMovesAll() {
  DataFolder folder;
  QVERIFY(folder.makeRepository());
  QStringList paths;
  paths.reserve(1200);
  for (int i = 0; i < 1200; ++i) {
    paths.append(u"note %1.md"_s.arg(i));
    QVERIFY(folder.put(paths.last(), QByteArray::number(i)));
  }
  RecycleBin bin = folder.bin(7);

  const auto moved = bin.moveToBin(paths);
  QVERIFY2(moved, errorOf(moved).constData());
  const auto items = bin.items();
  QVERIFY2(items, errorOf(items).constData());
  QCOMPARE(items->size(), qsizetype{1200});
  QCOMPARE(QDir(folder.notePath(QString())).entryList(QDir::Files),
           QStringList());
  const QDir trash(folder.trashPath());
  QCOMPARE(trash.entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 1200);
}

void tst_RecycleBin::deleteWithAnIndexThatCannotBeWrittenMovesNothing() {
  DataFolder folder;
  QVERIFY(folder.makeRepository());
  QVERIFY(folder.put(u"Ideas.md"_s, "ideas\n"));
  RecycleBin bin = folder.bin(7);

  {
    const FileSizeLimit limit(16);
    QVERIFY(limit.isSet());
    QVERIFY(!bin.moveToBin({u"Ideas.md"_s}));
  }
  QCOMPARE(folder.contentOf(u"Ideas.md"_s), "ideas\n"_ba);
}

void tst_RecycleBin::expiredItemThatCannotBeRemovedDoesNotFailADelete() {
  DataFolder folder;
  QVERIFY(folder.makeRepository());
  QVERIFY(folder.put(u"Old.md"_s, "old\n"));
  QVERIFY(folder.put(u"New.md"_s, "new\n"));
  RecycleBin bin = folder.bin(7);
  const auto first = bin.moveToBin({u"Old.md"_s});
  QVERIFY2(first, errorOf(first).constData());
  const auto items = bin.items();
  QVERIFY2(items && items->size() == 1, errorOf(items).constData());
  const PermissionChange locked(
      folder.trashPath() + u'/' +
          items->constFirst().id.toString(QUuid::WithoutBraces),
      QFileDevice::ReadOwner | QFileDevice::ExeOwner);
  QVERIFY(locked.isSet());

  folder.passDays(8);
  const auto second = bin.moveToBin({u"New.md"_s});
  QVERIFY2(second, errorOf(second).constData());
}

void tst_RecycleBin::deleteRefusesAnIndexOfAnotherShape_data() {
  QTest::addColumn<QByteArray>("json");
  QTest::newRow("not an object") << "[]"_ba;
  QTest::newRow("no list") << "{}"_ba;
  QTest::newRow("list that is not an array") << R"({"items": {}})"_ba;
}

void tst_RecycleBin::deleteRefusesAnIndexOfAnotherShape() {
  QFETCH(QByteArray, json);
  DataFolder folder;
  QVERIFY(folder.makeRepository());
  QVERIFY(folder.put(u"Ideas.md"_s, "ideas\n"));
  QVERIFY(QDir().mkpath(folder.trashPath()));
  const QString index = folder.trashPath() + u"/index.json"_s;
  QVERIFY(writeFile(index, json));
  RecycleBin bin = folder.bin(7);

  QVERIFY(!bin.moveToBin({u"Ideas.md"_s}));
  QCOMPARE(contentOf(index), json);
  QCOMPARE(folder.contentOf(u"Ideas.md"_s), "ideas\n"_ba);
}

QTEST_GUILESS_MAIN(tst_RecycleBin)
#include "tst_recyclebin.moc"
