#include "clock.h"
#include "notestore.h"
#include "repository.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>
#include <QtClassHelperMacros>

#include <csignal>
#include <expected>
#include <sys/resource.h>
#include <tuple>
#include <variant>

using namespace Qt::StringLiterals;

namespace {

template <typename T>
QByteArray errorOf(const std::expected<T, QString> &result) {
  return result ? QByteArray() : result.error().toUtf8();
}

QDateTime thursdayMorning() { return {QDate(2026, 3, 5), QTime(9, 15)}; }

NoteStore storeAt(const QTemporaryDir &root,
                  const RepositoryProperties &properties = {}) {
  return {QUrl::fromLocalFile(root.path()), properties,
          [] { return thursdayMorning(); }};
}

bool put(const QTemporaryDir &root, const QString &path, QByteArrayView bytes) {
  QFile file(root.filePath(path));
  return file.open(QIODevice::WriteOnly) &&
         file.write(bytes.data(), bytes.size()) == bytes.size();
}

QByteArray contentOf(const QTemporaryDir &root, const QString &path) {
  QFile file(root.filePath(path));
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QStringList filesIn(const QTemporaryDir &root) {
  return QDir(root.path()).entryList(QDir::Files | QDir::Hidden, QDir::Name);
}

// Writes past `bytes` fail in this process, as on a full disk.
class FileSizeLimit {
public:
  explicit FileSizeLimit(rlim_t bytes)
      : m_signalHandler(std::signal(SIGXFSZ, SIG_IGN)), m_set(limit(bytes)) {}
  ~FileSizeLimit() {
    if (m_set) {
      ::setrlimit(RLIMIT_FSIZE, &m_previous);
    }
    std::ignore = std::signal(SIGXFSZ, m_signalHandler);
  }
  Q_DISABLE_COPY_MOVE(FileSizeLimit)

  [[nodiscard]] bool isSet() const { return m_set; }

private:
  bool limit(rlim_t bytes) {
    if (::getrlimit(RLIMIT_FSIZE, &m_previous) != 0) {
      return false;
    }
    rlimit limited = m_previous;
    limited.rlim_cur = bytes;
    return ::setrlimit(RLIMIT_FSIZE, &limited) == 0;
  }

  rlimit m_previous{};
  void (*m_signalHandler)(int);
  bool m_set;
};

} // namespace

class tst_NoteStore : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void init();
  void saveWritesAConflictCopyAfterAnOutsideChange();
  void saveWritesAConflictCopyAfterAnOutsideDelete();
  void saveKeepsCrlfLineEndings();
  void sameContentWithANewTimeIsNotAConflict();
  void renameWithoutExtensionKeepsTheOldExtension();
  void renameRefusesANameThatExists();
  void failedSaveKeepsTheOldContent();
  void noTemporaryFileStaysAfterASave();
  void firstHeadingKeepsTheTypedTitle();
  void newNoteNameStartsWithTheDate();
  void secondNoteWithTheSameTitleGetsItsOwnName();
  void moveOf1200FilesToAnotherRepositoryLosesNone();
  void stoppedMoveKeepsEachFileOnOneSide();
  void listOfAMissingFolderIsAnError();
  void fileThatIsNotUtf8OpensReadOnly();
  void moveOntoANameThatExistsKeepsBothNotes_data();
  void moveOntoANameThatExistsKeepsBothNotes();
  void secondConflictCopyInOneSecondKeepsTheFirst();
  void saveKeepsTheByteOrderMark();
};

void tst_NoteStore::init() { QTest::failOnWarning(); }

void tst_NoteStore::saveWritesAConflictCopyAfterAnOutsideChange() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(put(root, u"Ideas.md"_s, "first\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QVERIFY(put(root, u"Ideas.md"_s, "changed outside\n"));

  const auto saved = store.save(u"Ideas.md"_s, u"edited\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  QVERIFY(std::holds_alternative<ConflictCopy>(*saved));
  const QString copy = std::get<ConflictCopy>(*saved).path;
  QCOMPARE(copy, u"Ideas (conflict 2026-03-05 091500).md"_s);
  QCOMPARE(contentOf(root, copy), "edited\n"_ba);
  QCOMPARE(contentOf(root, u"Ideas.md"_s), "changed outside\n"_ba);
}

void tst_NoteStore::saveWritesAConflictCopyAfterAnOutsideDelete() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(put(root, u"Ideas.md"_s, "first\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QVERIFY(QFile::remove(root.filePath(u"Ideas.md"_s)));

  const auto saved = store.save(u"Ideas.md"_s, u"edited\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  QVERIFY(std::holds_alternative<ConflictCopy>(*saved));
  QCOMPARE(contentOf(root, std::get<ConflictCopy>(*saved).path), "edited\n"_ba);
  QVERIFY(!QFileInfo::exists(root.filePath(u"Ideas.md"_s)));
}

void tst_NoteStore::saveKeepsCrlfLineEndings() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(put(root, u"Ideas.md"_s, "a\r\nb\r\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());

  const auto saved =
      store.save(u"Ideas.md"_s, note->text + u"c\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(contentOf(root, u"Ideas.md"_s), "a\r\nb\r\nc\r\n"_ba);
}

void tst_NoteStore::sameContentWithANewTimeIsNotAConflict() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(put(root, u"Ideas.md"_s, "same\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QFile touched(root.filePath(u"Ideas.md"_s));
  QVERIFY(touched.open(QIODevice::ReadWrite));
  QVERIFY(touched.setFileTime(thursdayMorning().addDays(-1),
                              QFileDevice::FileModificationTime));
  touched.close();

  const auto saved = store.save(u"Ideas.md"_s, u"edited\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  QVERIFY(std::holds_alternative<NoteStamp>(*saved));
  QCOMPARE(filesIn(root), QStringList{u"Ideas.md"_s});
  QCOMPARE(contentOf(root, u"Ideas.md"_s), "edited\n"_ba);
}

void tst_NoteStore::renameWithoutExtensionKeepsTheOldExtension() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(put(root, u"Ideas.md"_s, "ideas\n"));
  NoteStore store = storeAt(root);

  const auto renamed =
      store.rename({.path = u"Ideas.md"_s, .newName = u"Thoughts"_s});
  QVERIFY2(renamed, errorOf(renamed).constData());
  QCOMPARE(*renamed, u"Thoughts.md"_s);
  QCOMPARE(filesIn(root), QStringList{u"Thoughts.md"_s});
}

void tst_NoteStore::renameRefusesANameThatExists() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(put(root, u"A.md"_s, "a\n"));
  QVERIFY(put(root, u"B.md"_s, "b\n"));
  NoteStore store = storeAt(root);

  QVERIFY(!store.rename({.path = u"A.md"_s, .newName = u"B"_s}));
  QCOMPARE(contentOf(root, u"A.md"_s), "a\n"_ba);
  QCOMPARE(contentOf(root, u"B.md"_s), "b\n"_ba);
}

void tst_NoteStore::failedSaveKeepsTheOldContent() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(put(root, u"Ideas.md"_s, "old\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());

  {
    const FileSizeLimit limit(64);
    QVERIFY(limit.isSet());
    QVERIFY(!store.save(u"Ideas.md"_s, QString(1000, u'x'), note->file));
  }
  QCOMPARE(contentOf(root, u"Ideas.md"_s), "old\n"_ba);
}

void tst_NoteStore::noTemporaryFileStaysAfterASave() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(put(root, u"Ideas.md"_s, "old\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());

  const auto saved = store.save(u"Ideas.md"_s, u"new\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(filesIn(root), QStringList{u"Ideas.md"_s});
}

void tst_NoteStore::firstHeadingKeepsTheTypedTitle() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  NoteStore store = storeAt(root);

  const auto created =
      store.createNote({.folder = QString(), .title = u"What? Why: now"_s});
  QVERIFY2(created, errorOf(created).constData());
  QCOMPARE(*created, u"What_ Why_ now.md"_s);
  QVERIFY(contentOf(root, *created).startsWith("# What? Why: now\n"));
}

void tst_NoteStore::newNoteNameStartsWithTheDate() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  RepositoryProperties properties;
  properties.dateFormat = u"yyyyMMdd"_s;
  NoteStore store = storeAt(root, properties);

  const auto created =
      store.createNote({.folder = QString(), .title = u"Budget"_s});
  QVERIFY2(created, errorOf(created).constData());
  QCOMPARE(*created, u"20260305 Budget.md"_s);
}

void tst_NoteStore::secondNoteWithTheSameTitleGetsItsOwnName() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  NoteStore store = storeAt(root);
  const auto first =
      store.createNote({.folder = QString(), .title = u"Ideas"_s});
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(put(root, *first, "mine\n"));

  const auto second =
      store.createNote({.folder = QString(), .title = u"Ideas"_s});
  QVERIFY2(second, errorOf(second).constData());
  QCOMPARE(*second, u"Ideas 2.md"_s);
  QCOMPARE(contentOf(root, *first), "mine\n"_ba);
}

void tst_NoteStore::moveOf1200FilesToAnotherRepositoryLosesNone() {
  const QTemporaryDir sourceRoot;
  const QTemporaryDir targetRoot;
  QVERIFY(sourceRoot.isValid() && targetRoot.isValid());
  QStringList paths;
  paths.reserve(1200);
  for (int i = 0; i < 1200; ++i) {
    paths.append(u"note %1.md"_s.arg(i));
    QVERIFY(put(sourceRoot, paths.last(), QByteArray::number(i)));
  }
  NoteStore source = storeAt(sourceRoot);
  NoteStore target = storeAt(targetRoot);

  const auto moved = source.move(paths, target, QString());
  QVERIFY2(moved, errorOf(moved).constData());
  QCOMPARE(filesIn(sourceRoot), QStringList());
  for (int i = 0; i < 1200; ++i) {
    QCOMPARE(contentOf(targetRoot, paths.at(i)), QByteArray::number(i));
  }
}

void tst_NoteStore::stoppedMoveKeepsEachFileOnOneSide() {
  const QTemporaryDir sourceRoot;
  const QTemporaryDir targetRoot;
  QVERIFY(sourceRoot.isValid() && targetRoot.isValid());
  const QStringList paths{u"a.md"_s, u"b.md"_s, u"c.md"_s, u"d.md"_s};
  for (const QString &path : paths) {
    QVERIFY(put(sourceRoot, path, path.toUtf8()));
  }
  QVERIFY(QFile::setPermissions(sourceRoot.filePath(u"c.md"_s), {}));
  NoteStore source = storeAt(sourceRoot);
  NoteStore target = storeAt(targetRoot);

  QVERIFY(!source.move(paths, target, QString()));
  for (const QString &path : paths) {
    const bool inSource = QFileInfo::exists(sourceRoot.filePath(path));
    const bool inTarget = QFileInfo::exists(targetRoot.filePath(path));
    QVERIFY2(inSource != inTarget, qPrintable(path));
  }
}

void tst_NoteStore::listOfAMissingFolderIsAnError() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(QDir(root.path()).mkdir(u"empty"_s));
  const NoteStore store = storeAt(root);

  const auto empty = store.list(u"empty"_s);
  QVERIFY2(empty, errorOf(empty).constData());
  QVERIFY(empty->isEmpty());
  QVERIFY(!store.list(u"missing"_s));
}

void tst_NoteStore::fileThatIsNotUtf8OpensReadOnly() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(put(root, u"Latin.md"_s, "caf\xe9\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Latin.md"_s);
  QVERIFY2(note, errorOf(note).constData());

  QVERIFY(!note->file.validUtf8);
  QVERIFY(!store.save(u"Latin.md"_s, note->text, note->file));
  QCOMPARE(contentOf(root, u"Latin.md"_s), "caf\xe9\n"_ba);
}

void tst_NoteStore::moveOntoANameThatExistsKeepsBothNotes_data() {
  QTest::addColumn<bool>("sameRepository");
  QTest::addColumn<QString>("folder");
  QTest::newRow("inside one repository") << true << u"folder"_s;
  QTest::newRow("to another repository") << false << QString();
}

void tst_NoteStore::moveOntoANameThatExistsKeepsBothNotes() {
  QFETCH(bool, sameRepository);
  QFETCH(QString, folder);
  const QTemporaryDir sourceRoot;
  const QTemporaryDir otherRoot;
  QVERIFY(sourceRoot.isValid() && otherRoot.isValid());
  const QTemporaryDir &targetRoot = sameRepository ? sourceRoot : otherRoot;
  const QString prefix = folder.isEmpty() ? QString() : folder + u'/';
  QVERIFY(QDir(targetRoot.path()).mkpath(folder.isEmpty() ? u"."_s : folder));
  QVERIFY(put(sourceRoot, u"Ideas.md"_s, "moved\n"));
  QVERIFY(put(targetRoot, prefix + u"Ideas.md"_s, "kept\n"));
  NoteStore source = storeAt(sourceRoot);
  NoteStore otherStore = storeAt(otherRoot);
  NoteStore &target = sameRepository ? source : otherStore;

  const auto moved = source.move({u"Ideas.md"_s}, target, folder);
  QVERIFY2(moved, errorOf(moved).constData());
  QCOMPARE(*moved, QStringList{prefix + u"Ideas 2.md"_s});
  QCOMPARE(contentOf(targetRoot, prefix + u"Ideas.md"_s), "kept\n"_ba);
  QCOMPARE(contentOf(targetRoot, prefix + u"Ideas 2.md"_s), "moved\n"_ba);
}

void tst_NoteStore::secondConflictCopyInOneSecondKeepsTheFirst() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(put(root, u"Ideas.md"_s, "first\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());
  QVERIFY(put(root, u"Ideas.md"_s, "changed outside\n"));

  const auto first = store.save(u"Ideas.md"_s, u"one\n"_s, note->file);
  const auto second = store.save(u"Ideas.md"_s, u"two\n"_s, note->file);
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY2(second, errorOf(second).constData());
  QVERIFY(std::holds_alternative<ConflictCopy>(*first));
  QVERIFY(std::holds_alternative<ConflictCopy>(*second));
  QCOMPARE(contentOf(root, std::get<ConflictCopy>(*first).path), "one\n"_ba);
  QCOMPARE(contentOf(root, std::get<ConflictCopy>(*second).path), "two\n"_ba);
}

void tst_NoteStore::saveKeepsTheByteOrderMark() {
  const QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(put(root, u"Ideas.md"_s, "\xEF\xBB\xBF# Ideas\n"));
  NoteStore store = storeAt(root);
  const auto note = store.read(u"Ideas.md"_s);
  QVERIFY2(note, errorOf(note).constData());

  const auto saved =
      store.save(u"Ideas.md"_s, note->text + u"more\n"_s, note->file);
  QVERIFY2(saved, errorOf(saved).constData());
  QCOMPARE(contentOf(root, u"Ideas.md"_s), "\xEF\xBB\xBF# Ideas\nmore\n"_ba);
}

QTEST_GUILESS_MAIN(tst_NoteStore)
#include "tst_notestore.moc"
