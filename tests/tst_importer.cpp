#include "importer.h"
#include "testhelpers.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <array>
#include <atomic>
#include <expected>
#include <limits>
#include <optional>
#include <thread>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

constexpr qint64 noLimit = std::numeric_limits<qint64>::max();
constexpr qsizetype mebibyte = qsizetype{1024} * 1024;

// Each name in the folder at `path`, with the hidden ones.
QStringList namesIn(const QString &path) {
  return QDir(path).entryList(
      QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name);
}

} // namespace

class tst_Importer : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void importNeverReplacesAFile();
  void importOfAMissingSourceLeavesNothing();
  void cancelledImportLeavesNothing();
  void copyOverTheLimitLeavesNothing();
  void cancelDuringTheLastReadLeavesNothing();
};

void tst_Importer::importNeverReplacesAFile() {
  const QTemporaryDir repository;
  const QTemporaryDir camera;
  QVERIFY(repository.isValid() && camera.isValid());
  QVERIFY(QDir(repository.path()).mkdir(u"Photos"_s));
  QVERIFY(writeFile(repository.filePath(u"Photos/photo.jpg"_s), "last week"));
  QVERIFY(writeFile(camera.filePath(u"photo.jpg"_s), "today"));
  Importer importer(QUrl::fromLocalFile(repository.path()));
  const std::atomic_bool cancel = false;

  const auto copied =
      importer.copy(QUrl::fromLocalFile(camera.filePath(u"photo.jpg"_s)),
                    u"Photos"_s, cancel, noLimit);
  QVERIFY2(copied, errorOf(copied).constData());
  const auto placed = importer.place(copied->temporary, copied->fileName);
  QVERIFY2(placed, errorOf(placed).constData());

  QCOMPARE(*placed, u"Photos/photo 2.jpg"_s);
  QCOMPARE(contentOf(repository.filePath(u"Photos/photo.jpg"_s)), "last week");
  QCOMPARE(contentOf(repository.filePath(*placed)), "today");
}

void tst_Importer::importOfAMissingSourceLeavesNothing() {
  const QTemporaryDir repository;
  const QTemporaryDir camera;
  QVERIFY(repository.isValid() && camera.isValid());
  const QUrl source = QUrl::fromLocalFile(camera.filePath(u"photo.jpg"_s));
  Importer importer(QUrl::fromLocalFile(repository.path()));
  const std::atomic_bool cancel = false;

  QVERIFY(!importer.copy(source, {}, cancel, noLimit));
  // The temporary file goes away before its rename.
  QVERIFY(writeFile(camera.filePath(u"photo.jpg"_s), "today"));
  const auto copied = importer.copy(source, {}, cancel, noLimit);
  QVERIFY2(copied, errorOf(copied).constData());
  QVERIFY(QFile::remove(repository.filePath(copied->temporary)));
  QVERIFY(!importer.place(copied->temporary, copied->fileName));

  QCOMPARE(namesIn(repository.path()), QStringList());
}

void tst_Importer::cancelledImportLeavesNothing() {
  const QTemporaryDir repository;
  const QTemporaryDir camera;
  QVERIFY(repository.isValid() && camera.isValid());
  QVERIFY(writeFile(camera.filePath(u"video.mov"_s),
                    QByteArray(3 * mebibyte, 'v')));
  Importer importer(QUrl::fromLocalFile(repository.path()));
  const std::atomic_bool cancel = true;

  const auto copied =
      importer.copy(QUrl::fromLocalFile(camera.filePath(u"video.mov"_s)), {},
                    cancel, noLimit);

  QVERIFY(!copied);
  QCOMPARE(namesIn(repository.path()), QStringList());
}

void tst_Importer::copyOverTheLimitLeavesNothing() {
  const QTemporaryDir repository;
  const QTemporaryDir camera;
  QVERIFY(repository.isValid() && camera.isValid());
  QVERIFY(writeFile(camera.filePath(u"video.mov"_s),
                    QByteArray((2 * mebibyte) + 1, 'v')));
  Importer importer(QUrl::fromLocalFile(repository.path()));
  const std::atomic_bool cancel = false;

  const auto copied =
      importer.copy(QUrl::fromLocalFile(camera.filePath(u"video.mov"_s)), {},
                    cancel, mebibyte);

  QVERIFY(!copied);
  QCOMPARE(copied.error().stop, CopyStop::OverLimit);
  QCOMPARE(namesIn(repository.path()), QStringList());
}

// IMP-05: a cancel after the last check of the loop of the parts, as the end
// of the app during the flush of a large file.
void tst_Importer::cancelDuringTheLastReadLeavesNothing() {
  const QTemporaryDir repository;
  QVERIFY(repository.isValid());
  std::array<int, 2> ends{};
  QCOMPARE(::pipe(ends.data()), 0);
  QFile reader;
  QFile writer;
  QVERIFY(
      reader.open(ends[0], QIODevice::ReadOnly, QFileDevice::AutoCloseHandle));
  QVERIFY(
      writer.open(ends[1], QIODevice::WriteOnly, QFileDevice::AutoCloseHandle));
  Importer importer(QUrl::fromLocalFile(repository.path()));
  std::atomic_bool cancel = false;
  std::optional<std::expected<ImportedCopy, CopyError>> copied;
  std::thread copier([&] {
    copied = importer.copy(QUrl::fromLocalFile(u"/dev/fd/%1"_s.arg(ends[0])),
                           {}, cancel, noLimit);
  });
  // The end of the stream ends the copy, also when a check fails.
  const auto end = [&] {
    cancel = true;
    writer.close();
    if (copier.joinable()) {
      copier.join();
    }
  };
  const auto ended = qScopeGuard(end);
  // The copy made its temporary file, and waits in a read of the pipe.
  QTRY_COMPARE(namesIn(repository.path()).size(), 1);

  end();

  QVERIFY(copied.has_value());
  QVERIFY(!copied->has_value());
  QCOMPARE(namesIn(repository.path()), QStringList());
}

QTEST_GUILESS_MAIN(tst_Importer)
#include "tst_importer.moc"
