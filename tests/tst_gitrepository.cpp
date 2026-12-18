#include "formatregistry.h"
#include "githubtesting.h"
#include "gitlibrary.h"
#include "gitrepository.h"
#include "gittesting.h"
#include "markdownformat.h"
#include "testhelpers.h"

#ifdef QTZETTEL_FORMAT_CSV
#include "csvdocumentformat.h"
#endif
#ifdef QTZETTEL_FORMAT_IMAGE
#include "imageformat.h"
#endif
#ifdef QTZETTEL_FORMAT_PDF
#include "pdfformat.h"
#endif

#include <QByteArray>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QList>
#include <QScopeGuard>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>

#include <git2/blob.h>
#include <git2/commit.h>
#include <git2/oid.h>
#include <git2/refs.h>
#include <git2/repository.h>
#include <git2/signature.h>
#include <git2/tree.h>

#include <algorithm>
#include <atomic>
#include <expected>
#include <memory>
#include <optional>
#include <thread>
#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

template <typename T, void (*Release)(T *)> struct Releaser {
  void operator()(T *handle) const { Release(handle); }
};
template <typename T, void (*Release)(T *)>
using Owned = std::unique_ptr<T, Releaser<T, Release>>;

using OwnedRepository = Owned<git_repository, git_repository_free>;

// Markdown, and CSV in a build that has it.
const FormatRegistry &syncFormats() {
  static const FormatRegistry formats = [] {
    FormatRegistry made;
    // Formats with other extensions: nothing can refuse them.
    std::ignore = made.add(std::make_unique<MarkdownFormat>());
#ifdef QTZETTEL_FORMAT_CSV
    std::ignore = made.add(std::make_unique<CsvDocumentFormat>());
#endif
#ifdef QTZETTEL_FORMAT_IMAGE
    std::ignore = made.add(std::make_unique<ImageFormat>());
#endif
#ifdef QTZETTEL_FORMAT_PDF
    std::ignore = made.add(std::make_unique<PdfFormat>());
#endif
    return made;
  }();
  return formats;
}

GitSyncOptions syncOptions() {
  return {.branch = {},
          .message = u"Sync"_s,
          .committer = {.name = u"Tester"_s, .email = u"tester@example.com"_s},
          .now = thursdayMorning(),
          .formats = &syncFormats()};
}

// The two devices of a test, which share one history.
struct Devices {
  GitRepository first;
  GitRepository second;
};

// The bytes that each device writes at `path`.
struct Edits {
  QString path;
  QByteArray first;
  QByteArray second;
};

// The files of `folder` and of its subfolders, without the ones of .git.
QStringList filesIn(const QString &folder) {
  QStringList files;
  QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::System,
                  QDirIterator::Subdirectories);
  const QDir root(folder);
  while (it.hasNext()) {
    const QString path = root.relativeFilePath(it.next());
    if (!path.startsWith(u".git/"_s)) {
      files.append(path);
    }
  }
  files.sort();
  return files;
}

QStringList numberedNotes(int count) {
  QStringList names;
  names.reserve(count);
  for (int number = 1; number <= count; ++number) {
    names.append(u"n%1.md"_s.arg(number, 2, 10, u'0'));
  }
  return names;
}

// A bare remote and the folders of the devices that sync with it, in a
// temporary folder.
class Remote {
public:
  [[nodiscard]] bool isValid() const { return m_folder.isValid(); }

  [[nodiscard]] QString url() const { return m_folder.filePath(u"remote"_s); }
  [[nodiscard]] QString device(const QString &name) const {
    return m_folder.filePath(name);
  }

  // A bare repository whose HEAD names `branch`.
  [[nodiscard]] bool make(const QByteArray &branch = "main") const {
    return makeBareRemote(url(), branch.constData());
  }

  // The first device, with the remote as origin and the files `names`
  // synced.
  [[nodiscard]] std::expected<GitRepository, QString>
  firstDevice(const QStringList &names = {u"a.md"_s}) const {
    if (!QDir().mkpath(device(u"a"_s))) {
      return std::unexpected(u"No folder for the first device"_s);
    }
    for (const QString &name : names) {
      if (!writeFile(device(u"a/"_s + name), name.toUtf8())) {
        return std::unexpected(u"Cannot write "_s + name);
      }
    }
    auto repository = GitRepository::init(device(u"a"_s),
                                          {.url = url(), .branch = u"main"_s});
    if (!repository) {
      return std::unexpected(repository.error());
    }
    const auto synced = repository->sync(syncOptions(), {});
    if (!synced) {
      return std::unexpected(synced.error().message);
    }
    return *std::move(repository);
  }

  [[nodiscard]] std::expected<GitRepository, QString>
  cloneInto(const QString &name) const {
    return GitRepository::clone({.url = url(), .branch = {}}, device(name), {});
  }

  // The first device with a.md, and `bytes` at `path` unless they are empty,
  // synced, and a clone as the second device.
  [[nodiscard]] std::expected<Devices, QString>
  twoDevices(const QString &path, const QByteArray &bytes) const {
    auto first = firstDevice();
    if (!first) {
      return std::unexpected(first.error());
    }
    if (!bytes.isEmpty()) {
      if (!writeFile(device(u"a/"_s + path), bytes)) {
        return std::unexpected(u"Cannot write "_s + path);
      }
      const auto synced = first->sync(syncOptions(), {});
      if (!synced) {
        return std::unexpected(synced.error().message);
      }
    }
    auto second = cloneInto(u"b"_s);
    if (!second) {
      return std::unexpected(second.error());
    }
    return Devices{.first = *std::move(first), .second = *std::move(second)};
  }

  // The first device syncs its edit, then the second one syncs its edit, then
  // the first one syncs again. Returns the sync of the second device.
  [[nodiscard]] std::expected<GitSyncResult, QString>
  exchange(Devices &devices, const Edits &edits) const {
    if (!writeFile(device(u"a/"_s + edits.path), edits.first) ||
        !writeFile(device(u"b/"_s + edits.path), edits.second)) {
      return std::unexpected(u"Cannot write "_s + edits.path);
    }
    auto synced = devices.first.sync(syncOptions(), {});
    if (!synced) {
      return std::unexpected(synced.error().message);
    }
    auto merged = devices.second.sync(syncOptions(), {});
    if (!merged) {
      return std::unexpected(merged.error().message);
    }
    synced = devices.first.sync(syncOptions(), {});
    if (!synced) {
      return std::unexpected(synced.error().message);
    }
    return *std::move(merged);
  }

  // The files of a new clone of the remote.
  [[nodiscard]] QStringList remoteFiles() const {
    const QString folder = device(u"check"_s);
    if (!QDir(folder).removeRecursively()) {
      return {u"no folder for the check"_s};
    }
    const auto cloned = cloneInto(u"check"_s);
    if (!cloned) {
      return {cloned.error()};
    }
    return filesIn(folder);
  }

  // The commit of `branch` of the remote, or none.
  [[nodiscard]] std::optional<git_oid>
  head(const QByteArray &branch = "main") const {
    const OwnedRepository repository = openRemote();
    git_oid id{};
    if (!repository ||
        git_reference_name_to_id(&id, repository.get(),
                                 ("refs/heads/" + branch).constData()) != 0) {
      return std::nullopt;
    }
    return id;
  }

  [[nodiscard]] QString headMessage() const {
    const OwnedRepository repository = openRemote();
    const std::optional<git_oid> id = head();
    git_commit *commit = nullptr;
    if (!repository || !id ||
        git_commit_lookup(&commit, repository.get(), &*id) != 0) {
      return {};
    }
    const Owned<git_commit, git_commit_free> owner(commit);
    return QString::fromUtf8(git_commit_message(commit));
  }

  // Commits to main of the remote a note and a symbolic link to it.
  [[nodiscard]] bool commitSymbolicLink() const {
    const OwnedRepository repository = openRemote();
    if (!repository) {
      return false;
    }
    constexpr QByteArrayView note("# Note\n");
    constexpr QByteArrayView target("note.md");
    git_oid noteBlob{};
    git_oid linkBlob{};
    git_treebuilder *builder = nullptr;
    if (git_blob_create_from_buffer(&noteBlob, repository.get(), note.data(),
                                    static_cast<size_t>(note.size())) != 0 ||
        git_blob_create_from_buffer(&linkBlob, repository.get(), target.data(),
                                    static_cast<size_t>(target.size())) != 0 ||
        git_treebuilder_new(&builder, repository.get(), nullptr) != 0) {
      return false;
    }
    const Owned<git_treebuilder, git_treebuilder_free> builderOwner(builder);
    git_oid treeId{};
    git_tree *tree = nullptr;
    if (git_treebuilder_insert(nullptr, builder, "note.md", &noteBlob,
                               GIT_FILEMODE_BLOB) != 0 ||
        git_treebuilder_insert(nullptr, builder, "link", &linkBlob,
                               GIT_FILEMODE_LINK) != 0 ||
        git_treebuilder_write(&treeId, builder) != 0 ||
        git_tree_lookup(&tree, repository.get(), &treeId) != 0) {
      return false;
    }
    const Owned<git_tree, git_tree_free> treeOwner(tree);
    git_signature *signature = nullptr;
    if (git_signature_now(&signature, "Tester", "tester@example.com") != 0) {
      return false;
    }
    const Owned<git_signature, git_signature_free> signatureOwner(signature);
    git_oid commit{};
    return git_commit_create(&commit, repository.get(), "refs/heads/main",
                             signature, signature, nullptr, "Link", tree, 0,
                             nullptr) == 0;
  }

private:
  [[nodiscard]] OwnedRepository openRemote() const {
    git_repository *repository = nullptr;
    if (git_repository_open_bare(&repository,
                                 QFile::encodeName(url()).constData()) != 0) {
      return nullptr;
    }
    return OwnedRepository(repository);
  }

  QTemporaryDir m_folder;
};

} // namespace

class tst_GitRepository : public QObject {
  Q_OBJECT

private Q_SLOTS:
  void initTestCase();
  void init();
  void changesOfBothDevicesArriveOnBoth();
  void sameLineConflictTakesTheLocalLines();
  void noMergeStaysInProgress();
  void guardStopsFor12MissingFilesOf20();
  void guardLetsThrough6MissingFilesOf10();
  void guardLetsThroughHalfExactly();
  void refusedPushKeepsTheLocalCommit();
  void cloneWithNoBranchUsesTheRemoteDefault();
  void commitMessageHasTheDate();
  void syncWithNoCommitterCommits();
  void noChangeMakesNoCommit();
  void ignoredFilesStayLocal();
  void mergeKeepsAnIgnoredLocalFile();
  void urlWithSpacesReachesTheRemote();
  void temporaryFileOfASaveStaysLocal();
  void cloneCreatesNoSymbolicLink();
  void resetGoesBackToTheRemoteState();
  void syncReturnsTheChangedPaths();
  void cancelOfACloneLeavesNoFolder();
  void syncOfTwoDevicesKeepsBothRows_data();
  void syncOfTwoDevicesKeepsBothRows();
  void renamedFileMergesItsRows();
  void conflictCopyArrivesOnBothDevices_data();
  void conflictCopyArrivesOnBothDevices();
  void sameNameOnTwoDevicesKeepsBoth();
  void renameOntoANewFileKeepsBoth();
  void renameOntoAFileAddedBesideAnEditKeepsAll();
  void pdfOfTheSameNameOnTwoDevicesKeepsBoth();
  void notesMergeByLines();
  void tokenGoesToNoOtherHost_data();
  void tokenGoesToNoOtherHost();
  void remoteOnAnIpv6AddressGetsTheToken();

private:
  GitLibrary m_gitLibrary;
  // The configuration folders of libgit2, which hold no file.
  QTemporaryDir m_emptyConfiguration;
};

void tst_GitRepository::initTestCase() {
  QVERIFY(m_emptyConfiguration.isValid());
  QVERIFY(isolateGitConfiguration(m_emptyConfiguration.path()));
}

void tst_GitRepository::init() { QTest::failOnWarning(); }

void tst_GitRepository::changesOfBothDevicesArriveOnBoth() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto first = remote.firstDevice();
  QVERIFY2(first, errorOf(first).constData());
  auto second = remote.cloneInto(u"b"_s);
  QVERIFY2(second, errorOf(second).constData());

  QVERIFY(writeFile(remote.device(u"b/b.md"_s), "b"));
  auto synced = second->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  QVERIFY(writeFile(remote.device(u"a/c.md"_s), "c"));
  synced = first->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  synced = second->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());

  const QStringList all{u"a.md"_s, u"b.md"_s, u"c.md"_s};
  QCOMPARE(filesIn(remote.device(u"a"_s)), all);
  QCOMPARE(filesIn(remote.device(u"b"_s)), all);
}

void tst_GitRepository::sameLineConflictTakesTheLocalLines() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto first = remote.firstDevice({});
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(writeFile(remote.device(u"a/x.md"_s), "one\ntwo\nthree\n"));
  auto synced = first->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  auto second = remote.cloneInto(u"b"_s);
  QVERIFY2(second, errorOf(second).constData());

  QVERIFY(writeFile(remote.device(u"a/x.md"_s), "one\nfirst\nthree\n"));
  synced = first->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  QVERIFY(writeFile(remote.device(u"b/x.md"_s), "one\nsecond\nthree\n"));
  synced = second->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());

  QCOMPARE(contentOf(remote.device(u"b/x.md"_s)), "one\nsecond\nthree\n");
  synced = first->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  QCOMPARE(contentOf(remote.device(u"a/x.md"_s)), "one\nsecond\nthree\n");
}

void tst_GitRepository::noMergeStaysInProgress() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto first = remote.firstDevice({u"x.md"_s, u"y.md"_s});
  QVERIFY2(first, errorOf(first).constData());
  auto second = remote.cloneInto(u"b"_s);
  QVERIFY2(second, errorOf(second).constData());

  // The first device deletes the note that the second one changes.
  QVERIFY(QFile::remove(remote.device(u"a/x.md"_s)));
  auto synced = first->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  QVERIFY(writeFile(remote.device(u"b/x.md"_s), "changed"));
  synced = second->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());

  QVERIFY(!QFileInfo::exists(remote.device(u"b/.git/MERGE_HEAD"_s)));
  QCOMPARE(contentOf(remote.device(u"b/x.md"_s)), "changed");
  QVERIFY(writeFile(remote.device(u"b/z.md"_s), "z"));
  synced = second->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  QCOMPARE(remote.remoteFiles(),
           (QStringList{u"x.md"_s, u"y.md"_s, u"z.md"_s}));
}

void tst_GitRepository::guardStopsFor12MissingFilesOf20() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  const QStringList notes = numberedNotes(20);
  auto first = remote.firstDevice(notes);
  QVERIFY2(first, errorOf(first).constData());
  const QStringList removed = notes.first(12);
  for (const QString &note : removed) {
    QVERIFY(QFile::remove(remote.device(u"a/"_s + note)));
  }

  const auto synced = first->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());

  QVERIFY(synced->blocked);
  QCOMPARE(synced->guard.tracked, 20);
  QCOMPARE(synced->guard.missing, 12);
  QCOMPARE(remote.remoteFiles(), notes);
}

void tst_GitRepository::guardLetsThrough6MissingFilesOf10() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  const QStringList notes = numberedNotes(10);
  auto first = remote.firstDevice(notes);
  QVERIFY2(first, errorOf(first).constData());
  const QStringList removed = notes.first(6);
  for (const QString &note : removed) {
    QVERIFY(QFile::remove(remote.device(u"a/"_s + note)));
  }

  const auto synced = first->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());

  QVERIFY(!synced->blocked);
  QCOMPARE(remote.remoteFiles(), notes.sliced(6));
}

void tst_GitRepository::guardLetsThroughHalfExactly() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  const QStringList notes = numberedNotes(20);
  auto first = remote.firstDevice(notes);
  QVERIFY2(first, errorOf(first).constData());
  const QStringList removed = notes.first(10);
  for (const QString &note : removed) {
    QVERIFY(QFile::remove(remote.device(u"a/"_s + note)));
  }

  const auto synced = first->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());

  QVERIFY(!synced->blocked);
  QCOMPARE(remote.remoteFiles(), notes.sliced(10));
}

void tst_GitRepository::refusedPushKeepsTheLocalCommit() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto first = remote.firstDevice();
  QVERIFY2(first, errorOf(first).constData());
  auto second = remote.cloneInto(u"b"_s);
  QVERIFY2(second, errorOf(second).constData());
  QVERIFY(writeFile(remote.device(u"a/x.md"_s), "x"));
  QVERIFY(writeFile(remote.device(u"b/y.md"_s), "y"));

  // The second device pushes after the fetch of the first one.
  std::optional<std::expected<GitSyncResult, GitSyncError>> moved;
  const GitTransfer transfer{
      .progress =
          [&moved, &second](const GitProgress &progress) {
            if (progress.stage == GitStage::Push && !moved) {
              moved = second->sync(syncOptions(), {});
            }
          },
      .cancel = nullptr,
      .login = {}};
  const auto synced = first->sync(syncOptions(), transfer);
  QVERIFY2(synced, errorOf(synced).constData());

  QVERIFY(moved.has_value());
  QVERIFY2(*moved, errorOf(*moved).constData());
  QCOMPARE(remote.remoteFiles(),
           (QStringList{u"a.md"_s, u"x.md"_s, u"y.md"_s}));
}

void tst_GitRepository::cloneWithNoBranchUsesTheRemoteDefault() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make("trunk"));
  QVERIFY(QDir().mkpath(remote.device(u"a"_s)));
  QVERIFY(writeFile(remote.device(u"a/a.md"_s), "a"));
  auto first = GitRepository::init(remote.device(u"a"_s),
                                   {.url = remote.url(), .branch = u"trunk"_s});
  QVERIFY2(first, errorOf(first).constData());
  const auto synced = first->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());

  const auto second = remote.cloneInto(u"b"_s);
  QVERIFY2(second, errorOf(second).constData());

  QCOMPARE(filesIn(remote.device(u"b"_s)), QStringList{u"a.md"_s});
  const auto branch = second->branch();
  QVERIFY2(branch, errorOf(branch).constData());
  QCOMPARE(*branch, u"trunk"_s);
}

void tst_GitRepository::commitMessageHasTheDate() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto first = remote.firstDevice();
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(writeFile(remote.device(u"a/b.md"_s), "b"));
  GitSyncOptions options = syncOptions();
  options.message = u"Sync $$yyyy-MM-dd HH:mm$$"_s;

  const auto synced = first->sync(options, {});
  QVERIFY2(synced, errorOf(synced).constData());

  QCOMPARE(remote.headMessage().trimmed(), u"Sync 2026-03-05 09:15"_s);
}

void tst_GitRepository::syncWithNoCommitterCommits() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto first = remote.firstDevice();
  QVERIFY2(first, errorOf(first).constData());
  QVERIFY(writeFile(remote.device(u"a/b.md"_s), "b"));
  GitSyncOptions options = syncOptions();
  options.committer = {};

  const auto synced = first->sync(options, {});

  QVERIFY2(synced, errorOf(synced).constData());
  QCOMPARE(remote.remoteFiles(), (QStringList{u"a.md"_s, u"b.md"_s}));
}

void tst_GitRepository::noChangeMakesNoCommit() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto first = remote.firstDevice();
  QVERIFY2(first, errorOf(first).constData());
  const std::optional<git_oid> before = remote.head();
  QVERIFY(before);

  const auto synced = first->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());

  const std::optional<git_oid> after = remote.head();
  QVERIFY(after);
  QVERIFY(git_oid_equal(&*before, &*after) != 0);
  QVERIFY(synced->committed.isEmpty());
}

void tst_GitRepository::ignoredFilesStayLocal() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  QVERIFY(QDir().mkpath(remote.device(u"a"_s)));
  QVERIFY(writeFile(remote.device(u"a/.gitignore"_s), "secret.md\n"));
  QVERIFY(writeFile(remote.device(u"a/secret.md"_s), "secret"));

  const auto first = remote.firstDevice();
  QVERIFY2(first, errorOf(first).constData());

  QCOMPARE(remote.remoteFiles(), (QStringList{u".gitignore"_s, u"a.md"_s}));
}

void tst_GitRepository::mergeKeepsAnIgnoredLocalFile() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  QVERIFY(QDir().mkpath(remote.device(u"a"_s)));
  QVERIFY(writeFile(remote.device(u"a/.gitignore"_s), "x.md\n"));
  auto first = remote.firstDevice();
  QVERIFY2(first, errorOf(first).constData());
  auto second = remote.cloneInto(u"b"_s);
  QVERIFY2(second, errorOf(second).constData());
  QVERIFY(writeFile(remote.device(u"b/x.md"_s), "mine"));
  QVERIFY(writeFile(remote.device(u"a/.gitignore"_s), ""));
  QVERIFY(writeFile(remote.device(u"a/x.md"_s), "theirs"));
  const auto pushed = first->sync(syncOptions(), {});
  QVERIFY2(pushed, errorOf(pushed).constData());

  std::ignore = second->sync(syncOptions(), {});

  QCOMPARE(contentOf(remote.device(u"b/x.md"_s)), "mine");
}

void tst_GitRepository::urlWithSpacesReachesTheRemote() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  QVERIFY(QDir().mkpath(remote.device(u"a"_s)));
  QVERIFY(writeFile(remote.device(u"a/a.md"_s), "a"));
  auto first = GitRepository::init(
      remote.device(u"a"_s),
      {.url = u"  "_s + remote.url() + u" \n"_s, .branch = u"main"_s});
  QVERIFY2(first, errorOf(first).constData());

  const auto synced = first->sync(syncOptions(), {});

  QVERIFY2(synced, errorOf(synced).constData());
  QCOMPARE(remote.remoteFiles(), QStringList{u"a.md"_s});
}

void tst_GitRepository::temporaryFileOfASaveStaysLocal() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  QVERIFY(QDir().mkpath(remote.device(u"a/folder"_s)));
  QVERIFY(writeFile(remote.device(u"a/.Ideas.md.3f2a9c1e.tmp"_s), "half"));
  QVERIFY(writeFile(remote.device(u"a/folder/.b.md.0000ffff.tmp"_s), "half"));

  const auto first = remote.firstDevice();
  QVERIFY2(first, errorOf(first).constData());

  QCOMPARE(remote.remoteFiles(), QStringList{u"a.md"_s});
}

void tst_GitRepository::cloneCreatesNoSymbolicLink() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  QVERIFY(remote.commitSymbolicLink());

  const auto cloned = remote.cloneInto(u"b"_s);
  QVERIFY2(cloned, errorOf(cloned).constData());

  const QFileInfo link(remote.device(u"b/link"_s));
  QVERIFY(!link.isSymLink());
  QVERIFY(link.isFile());
  QCOMPARE(contentOf(link.filePath()), "note.md");
}

void tst_GitRepository::resetGoesBackToTheRemoteState() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto first = remote.firstDevice();
  QVERIFY2(first, errorOf(first).constData());
  const std::optional<git_oid> synced = remote.head();
  QVERIFY(synced);
  // With the remote away, the sync commits and does not push.
  const QString away = remote.device(u"away"_s);
  QVERIFY(QDir().rename(remote.url(), away));
  QVERIFY(writeFile(remote.device(u"a/a.md"_s), "local"));
  QVERIFY(writeFile(remote.device(u"a/x.md"_s), "x"));
  QVERIFY(!first->sync(syncOptions(), {}));
  QVERIFY(QDir().rename(away, remote.url()));

  const auto plan = first->resetPlan({}, {});
  QVERIFY2(plan, errorOf(plan).constData());
  QCOMPARE(plan->paths, (QStringList{u"a.md"_s, u"x.md"_s}));
  const auto reset = first->reset(*plan);
  QVERIFY2(reset, errorOf(reset).constData());

  QCOMPARE(filesIn(remote.device(u"a"_s)), QStringList{u"a.md"_s});
  QCOMPARE(contentOf(remote.device(u"a/a.md"_s)), "a.md");
  const auto after = first->sync(syncOptions(), {});
  QVERIFY2(after, errorOf(after).constData());
  const std::optional<git_oid> head = remote.head();
  QVERIFY(head);
  QVERIFY(git_oid_equal(&*synced, &*head) != 0);
}

void tst_GitRepository::syncReturnsTheChangedPaths() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto first = remote.firstDevice({u"a.md"_s, u"gone.md"_s});
  QVERIFY2(first, errorOf(first).constData());
  auto second = remote.cloneInto(u"b"_s);
  QVERIFY2(second, errorOf(second).constData());
  QVERIFY(writeFile(remote.device(u"b/a.md"_s), "changed"));
  QVERIFY(writeFile(remote.device(u"b/b.md"_s), "b"));
  QVERIFY(QFile::remove(remote.device(u"b/gone.md"_s)));
  auto synced = second->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());

  synced = first->sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());

  const QList<GitFileChange> expected{
      {.path = u"a.md"_s, .kind = GitChangeKind::Modified},
      {.path = u"b.md"_s, .kind = GitChangeKind::Added},
      {.path = u"gone.md"_s, .kind = GitChangeKind::Deleted},
  };
  QCOMPARE(synced->received, expected);
}

void tst_GitRepository::cancelOfACloneLeavesNoFolder() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  const auto first = remote.firstDevice(numberedNotes(20));
  QVERIFY2(first, errorOf(first).constData());
  std::atomic_bool cancel = false;
  int reports = 0;
  const GitTransfer transfer{.progress =
                                 [&cancel, &reports](const GitProgress &) {
                                   ++reports;
                                   cancel = true;
                                 },
                             .cancel = &cancel,
                             .login = {}};
  // The app clones into a folder that it made, which libgit2 leaves.
  QVERIFY(QDir().mkpath(remote.device(u"b"_s)));

  const auto cloned = GitRepository::clone({.url = remote.url(), .branch = {}},
                                           remote.device(u"b"_s), transfer);

  QVERIFY(reports > 0);
  QVERIFY(!cloned);
  QVERIFY(!QFileInfo::exists(remote.device(u"b"_s)));
}

void tst_GitRepository::syncOfTwoDevicesKeepsBothRows_data() {
  QTest::addColumn<QByteArray>("ancestor");
  QTest::addColumn<QByteArray>("first");
  QTest::addColumn<QByteArray>("second");
  QTest::addColumn<QByteArray>("expected");

  QTest::newRow("C35: neighbor rows changed")
      << "name,qty\napple,1\npear,2\nplum,3\n"_ba
      << "name,qty\napple,1\npear,20\nplum,3\n"_ba
      << "name,qty\napple,1\npear,2\nplum,30\n"_ba
      << "name,qty\napple,1\npear,20\nplum,30\n"_ba;
  QTest::newRow("C37: a row added on each device")
      << "name,qty\napple,1\n"_ba << "name,qty\napple,1\npear,2\n"_ba
      << "name,qty\napple,1\nplum,3\n"_ba
      << "name,qty\napple,1\nplum,3\npear,2\n"_ba;
}

void tst_GitRepository::syncOfTwoDevicesKeepsBothRows() {
  QFETCH(QByteArray, ancestor);
  QFETCH(QByteArray, first);
  QFETCH(QByteArray, second);
  QFETCH(QByteArray, expected);
  if (syncFormats().format(u"csv") == nullptr) {
    QSKIP("This build has no CSV format");
  }
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto devices = remote.twoDevices(u"data.csv"_s, ancestor);
  QVERIFY2(devices, errorOf(devices).constData());

  const auto merged = remote.exchange(
      *devices, {.path = u"data.csv"_s, .first = first, .second = second});

  QVERIFY2(merged, errorOf(merged).constData());
  QCOMPARE(merged->merged, QStringList{u"data.csv"_s});
  QCOMPARE(contentOf(remote.device(u"a/data.csv"_s)), expected);
  QCOMPARE(contentOf(remote.device(u"b/data.csv"_s)), expected);
}

void tst_GitRepository::renamedFileMergesItsRows() {
  if (syncFormats().format(u"csv") == nullptr) {
    QSKIP("This build has no CSV format");
  }
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto devices = remote.twoDevices(
      u"data.csv"_s, "name,qty\napple,1\npear,2\nplum,3\nfig,4\nkiwi,5\n"_ba);
  QVERIFY2(devices, errorOf(devices).constData());
  QVERIFY(QFile::remove(remote.device(u"a/data.csv"_s)));
  QVERIFY(writeFile(remote.device(u"a/table.csv"_s),
                    "name,qty\napple,10\npear,2\nplum,3\nfig,4\nkiwi,5\n"));
  auto synced = devices->first.sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  QVERIFY(writeFile(remote.device(u"b/data.csv"_s),
                    "name,qty\napple,1\npear,20\nplum,3\nfig,4\nkiwi,5\n"));

  synced = devices->second.sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  synced = devices->first.sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());

  const QStringList folders{u"a"_s, u"b"_s};
  for (const QString &folder : folders) {
    QCOMPARE(filesIn(remote.device(folder)),
             (QStringList{u"a.md"_s, u"table.csv"_s}));
    QCOMPARE(contentOf(remote.device(folder + u"/table.csv"_s)),
             "name,qty\napple,10\npear,20\nplum,3\nfig,4\nkiwi,5\n");
  }
}

void tst_GitRepository::conflictCopyArrivesOnBothDevices_data() {
  QTest::addColumn<QByteArray>("ancestor");
  QTest::addColumn<QByteArray>("first");
  QTest::addColumn<QByteArray>("second");

  QTest::newRow("C38: a changed cell and a deleted column")
      << "a,b,c\n1,2,3\n4,5,6\n"_ba << "a,b,c\n1,9,3\n4,5,6\n"_ba
      << "a,c\n1,3\n4,6\n"_ba;
  QTest::newRow("C48: a file that both devices added")
      << QByteArray() << "x,y\n1,2\n"_ba << "x,y\n3,4\n"_ba;
}

void tst_GitRepository::conflictCopyArrivesOnBothDevices() {
  QFETCH(QByteArray, ancestor);
  QFETCH(QByteArray, first);
  QFETCH(QByteArray, second);
  if (syncFormats().format(u"csv") == nullptr) {
    QSKIP("This build has no CSV format");
  }
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto devices = remote.twoDevices(u"data.csv"_s, ancestor);
  QVERIFY2(devices, errorOf(devices).constData());

  const auto merged = remote.exchange(
      *devices, {.path = u"data.csv"_s, .first = first, .second = second});

  QVERIFY2(merged, errorOf(merged).constData());
  const QString copy = u"data (conflict 2026-03-05 091500).csv"_s;
  const QStringList folders{u"a"_s, u"b"_s};
  for (const QString &folder : folders) {
    QCOMPARE(filesIn(remote.device(folder)),
             (QStringList{u"a.md"_s, copy, u"data.csv"_s}));
    QCOMPARE(contentOf(remote.device(folder + u"/data.csv"_s)), second);
    QCOMPARE(contentOf(remote.device(folder + u'/' + copy)), first);
  }
}

// One device renamed old.csv to data.csv, and the other one added a new
// data.csv: the file of the other device stayed only in the history.
void tst_GitRepository::renameOntoANewFileKeepsBoth() {
  if (syncFormats().format(u"csv") == nullptr) {
    QSKIP("This build has no CSV format");
  }
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  const QByteArray renamed = "name,qty\napple,1\npear,2\nplum,3\n";
  const QByteArray added = "town,people\nBern,140000\n";
  auto devices = remote.twoDevices(u"old.csv"_s, renamed);
  QVERIFY2(devices, errorOf(devices).constData());
  QVERIFY(QFile::rename(remote.device(u"a/old.csv"_s),
                        remote.device(u"a/data.csv"_s)));
  auto synced = devices->first.sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  QVERIFY(writeFile(remote.device(u"b/data.csv"_s), added));

  synced = devices->second.sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  synced = devices->first.sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());

  const QString copy = u"data (conflict 2026-03-05 091500).csv"_s;
  const QStringList folders{u"a"_s, u"b"_s};
  for (const QString &folder : folders) {
    QCOMPARE(filesIn(remote.device(folder)),
             (QStringList{u"a.md"_s, copy, u"data.csv"_s}));
    QCOMPARE(contentOf(remote.device(folder + u"/data.csv"_s)), added);
    QCOMPARE(contentOf(remote.device(folder + u'/' + copy)), renamed);
  }
}

// One device renamed and changed old.csv to data.csv. The other one changed
// old.csv and added a new data.csv: two merges wrote data.csv, and the new
// file stayed only in the history.
void tst_GitRepository::renameOntoAFileAddedBesideAnEditKeepsAll() {
  if (syncFormats().format(u"csv") == nullptr) {
    QSKIP("This build has no CSV format");
  }
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto devices =
      remote.twoDevices(u"old.csv"_s, "name,qty\napple,1\npear,2\nplum,3\n");
  QVERIFY2(devices, errorOf(devices).constData());
  QVERIFY(QFile::rename(remote.device(u"a/old.csv"_s),
                        remote.device(u"a/data.csv"_s)));
  QVERIFY(writeFile(remote.device(u"a/data.csv"_s),
                    "name,qty\napple,5\npear,2\nplum,3\n"));
  auto synced = devices->first.sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  QVERIFY(writeFile(remote.device(u"b/old.csv"_s),
                    "name,qty\napple,1\npear,2\nplum,9\n"));
  const QByteArray added = "town,people\nBern,140000\n";
  QVERIFY(writeFile(remote.device(u"b/data.csv"_s), added));

  synced = devices->second.sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());
  synced = devices->first.sync(syncOptions(), {});
  QVERIFY2(synced, errorOf(synced).constData());

  const QString copy = u"data (conflict 2026-03-05 091500).csv"_s;
  const QStringList folders{u"a"_s, u"b"_s};
  for (const QString &folder : folders) {
    QCOMPARE(filesIn(remote.device(folder)),
             (QStringList{u"a.md"_s, copy, u"data.csv"_s, u"old.csv"_s}));
    QCOMPARE(contentOf(remote.device(folder + u"/data.csv"_s)),
             QByteArray("name,qty\napple,5\npear,2\nplum,9\n"));
    QCOMPARE(contentOf(remote.device(folder + u'/' + copy)), added);
  }
}

void tst_GitRepository::sameNameOnTwoDevicesKeepsBoth() {
  if (syncFormats().format(u"image") == nullptr) {
    QSKIP("This build has no image format");
  }
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto devices = remote.twoDevices(u"IMG_0001.png"_s, QByteArray());
  QVERIFY2(devices, errorOf(devices).constData());
  const QByteArray first("\x89PNG\r\n\x1a\nfirst photo\x00\x01", 21);
  const QByteArray second("\x89PNG\r\n\x1a\nsecond photo\x00\x02", 22);

  const auto merged = remote.exchange(
      *devices, {.path = u"IMG_0001.png"_s, .first = first, .second = second});

  QVERIFY2(merged, errorOf(merged).constData());
  const QString copy = u"IMG_0001 (conflict 2026-03-05 091500).png"_s;
  const QStringList folders{u"a"_s, u"b"_s};
  for (const QString &folder : folders) {
    QCOMPARE(filesIn(remote.device(folder)),
             (QStringList{copy, u"IMG_0001.png"_s, u"a.md"_s}));
    QCOMPARE(contentOf(remote.device(folder + u"/IMG_0001.png"_s)), second);
    QCOMPARE(contentOf(remote.device(folder + u'/' + copy)), first);
  }
}

void tst_GitRepository::pdfOfTheSameNameOnTwoDevicesKeepsBoth() {
  if (syncFormats().format(u"pdf") == nullptr) {
    QSKIP("This build has no PDF format");
  }
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto devices = remote.twoDevices(u"paper.pdf"_s, QByteArray());
  QVERIFY2(devices, errorOf(devices).constData());
  // Lines that a merge by lines would join into one file.
  const QByteArray first("%PDF-1.4\nfirst\n%%EOF\n");
  const QByteArray second("%PDF-1.4\nsecond\n%%EOF\n");

  const auto merged = remote.exchange(
      *devices, {.path = u"paper.pdf"_s, .first = first, .second = second});

  QVERIFY2(merged, errorOf(merged).constData());
  const QString copy = u"paper (conflict 2026-03-05 091500).pdf"_s;
  const QStringList folders{u"a"_s, u"b"_s};
  for (const QString &folder : folders) {
    QCOMPARE(filesIn(remote.device(folder)),
             (QStringList{u"a.md"_s, copy, u"paper.pdf"_s}));
    QCOMPARE(contentOf(remote.device(folder + u"/paper.pdf"_s)), second);
    QCOMPARE(contentOf(remote.device(folder + u'/' + copy)), first);
  }
}

void tst_GitRepository::notesMergeByLines() {
  const Remote remote;
  QVERIFY(remote.isValid() && remote.make());
  auto devices =
      remote.twoDevices(u"x.md"_s, "one\ntwo\nthree\nfour\nfive\n"_ba);
  QVERIFY2(devices, errorOf(devices).constData());

  const auto merged =
      remote.exchange(*devices, {.path = u"x.md"_s,
                                 .first = "ONE\ntwo\nthree\nfour\nfive\n"_ba,
                                 .second = "one\ntwo\nthree\nfour\nFIVE\n"_ba});

  QVERIFY2(merged, errorOf(merged).constData());
  QVERIFY(merged->merged.isEmpty());
  const QStringList folders{u"a"_s, u"b"_s};
  for (const QString &folder : folders) {
    QCOMPARE(filesIn(remote.device(folder)),
             (QStringList{u"a.md"_s, u"x.md"_s}));
    QCOMPARE(contentOf(remote.device(folder + u"/x.md"_s)),
             "ONE\ntwo\nthree\nfour\nFIVE\n");
  }
}

void tst_GitRepository::tokenGoesToNoOtherHost_data() {
  QTest::addColumn<QByteArray>("otherHost");
  // Another name of the loopback host.
  QTest::newRow("another host") << QByteArray("localhost");
  QTest::newRow("another port") << QByteArray("127.0.0.1");
}

// A redirect of an HTTP remote to another host, or to another port of its
// host, got the token of the remote.
void tst_GitRepository::tokenGoesToNoOtherHost() {
  QFETCH(const QByteArray, otherHost);
  GitHubServer origin;
  GitHubServer other;
  QVERIFY(origin.isListening() && other.isListening());
  const QByteArray refs = "/notes.git/info/refs?service=git-upload-pack";
  const QByteArray otherBase =
      "http://" + otherHost + ':' + QByteArray::number(other.url().port());
  origin.on(
      "GET", refs,
      {.status = 302, .headers = {{"Location", otherBase + refs}}, .body = {}});
  other.on("GET", refs,
           {.status = 401,
            .headers = {{"WWW-Authenticate", R"(Basic realm="git")"}},
            .body = {}});
  const QTemporaryDir folder;
  QVERIFY(folder.isValid());
  const GitTransfer transfer{
      .progress = {},
      .cancel = nullptr,
      .login = {.userName = u"octocat"_s, .password = u"ghp_t0kenOfTheTest"_s},
      .hostKey = nullptr};
  std::atomic_bool done = false;
  std::thread clone([&] {
    std::ignore = GitRepository::clone(
        {.url = origin.url().toString() + u"/notes.git"_s, .branch = {}},
        folder.filePath(u"clone"_s), transfer);
    done = true;
  });
  const auto join = qScopeGuard([&clone] { clone.join(); });

  QTRY_VERIFY(done.load());

  QVERIFY(!other.requests().isEmpty());
  for (const HttpRequest &request : other.requests()) {
    QCOMPARE(headerOf(request, "authorization"), QByteArray());
  }
}

// libgit2 gives the callback an IPv6 address with no brackets, and a remote
// on an IPv6 address got no credentials.
void tst_GitRepository::remoteOnAnIpv6AddressGetsTheToken() {
  GitHubServer server{QHostAddress(QHostAddress::LocalHostIPv6)};
  if (!server.isListening()) {
    QSKIP("This machine has no IPv6 loopback address");
  }
  server.on("GET", "/notes.git/info/refs?service=git-upload-pack",
            {.status = 401,
             .headers = {{"WWW-Authenticate", R"(Basic realm="git")"}},
             .body = {}});
  const QTemporaryDir folder;
  QVERIFY(folder.isValid());
  const GitTransfer transfer{
      .progress = {},
      .cancel = nullptr,
      .login = {.userName = u"octocat"_s, .password = u"ghp_t0kenOfTheTest"_s},
      .hostKey = nullptr};
  std::atomic_bool done = false;
  std::thread clone([&] {
    std::ignore = GitRepository::clone(
        {.url = server.url().toString() + u"/notes.git"_s, .branch = {}},
        folder.filePath(u"clone"_s), transfer);
    done = true;
  });
  const auto join = qScopeGuard([&clone] { clone.join(); });

  QTRY_VERIFY(done.load());

  QVERIFY(!server.requests().isEmpty());
  QVERIFY(
      std::ranges::any_of(server.requests(), [](const HttpRequest &request) {
        return headerOf(request, "authorization") ==
               "Basic " + QByteArray("octocat:ghp_t0kenOfTheTest").toBase64();
      }));
}

QTEST_GUILESS_MAIN(tst_GitRepository)
#include "tst_gitrepository.moc"
