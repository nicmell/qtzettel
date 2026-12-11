# Plan: changes to StorageKit

## Goal

QtZettel keeps its private repositories in its app data folder. It reaches the files through `Dir`
and `File` of StorageKit, with a `file://` root. Today StorageKit is not safe for that use.

This plan has two parts:

- Part A makes a `file://` root safe on desktop and adds an atomic save. QtZettel needs it before
  its phase 1.
- Part B makes a `file://` root work on Android. QtZettel needs it before its Android version.

## Before you start

Do this work in the StorageKit repository, `git@github.com:nicmell/StorageKit.git`. Do not do it
in the submodule folder of QtZettel. QtZettel pins commit `69d36a4`.

Read `CLAUDE.md` and `README.md` of StorageKit first.

Build and test, from its README:

```sh
cmake -DCMAKE_PREFIX_PATH=/opt/qt/6.12.0/macos -DCMAKE_BUILD_TYPE=Debug -B build -S .
cmake --build build -j
ctest --test-dir build
```

StorageKit has no presets, no lint configuration and no hooks. `ctest` covers the desktop backend
only. A change under `src/android/` needs a device or an emulator.

Conventions, from the history of the repository:

- One branch for each change, with a name in kebab-case, such as `fix-save-file-create`.
- Merge through a pull request on GitHub.
- A commit subject is an imperative sentence with no type prefix. The body gives the reason.
- A bug fix starts with the test that reproduces the bug.

## The code today

These facts come from a reading of commit `69d36a4`. Make sure that they still hold.

| Fact | Where |
|---|---|
| `LocalBackend` keeps `m_rootDir`, which is empty for a root that is not a local file URL | `src/local/localbackend.cpp:47-48` |
| `abs(path)` returns `m_rootDir + '/' + path`. With an empty root that is `"/" + path` | `src/local/localbackend.cpp:137-140` |
| The nine operations of `LocalBackend` never call `isValid()`. Only `Dir::exists()` calls it | `src/local/localbackend.cpp:64-117`, `src/dir.cpp:19` |
| `Dir::rmdir("")` removes the current folder, provided that the folder is empty. `Dir::mkdir("")` creates the root | `src/dir.cpp:115-117`, `src/internal_p.h:26-40` |
| `File::open(WriteOnly)` truncates the file in place | `src/internal_p.h:42-57` |
| `File` has no flush and no `fsync`. `close()` returns nothing | `src/file.cpp:88-92` |
| `Dir::rename` on desktop is `::rename`, which replaces an existing target | `src/local/localbackend.cpp:102` |
| On Android, `rename` refuses an existing target with `EEXIST` | `src/android/safbackend.cpp:213-214` |
| `createBackend` returns `LocalBackend` on desktop and `SafBackend` on Android, for any URL | `src/local/localbackend.cpp:148-151`, `src/android/safbackend.cpp:345-347` |
| Both backend files define the same six free functions. CMake compiles one of the two files | `CMakeLists.txt:41-49` |
| The tests are 12 functions in one file. `init()` makes a new `QTemporaryDir` and a new `Dir` | `tests/tst_localbackend.cpp:15-21` |

The first two rows together are a bug. With a root such as `content://x` on desktop, `mkdir`,
`open`, `rename` and `unlink` act on paths under the filesystem root.

## Part A, step 1: an invalid root makes each operation fail

Branch: `reject-invalid-root`.

Tests first, in `tests/tst_localbackend.cpp`:

| Test | Bug that it catches |
|---|---|
| `mkdirFailsOnARootThatIsNotAFileUrl` | A `Dir` with the root `content://x` creates a folder under the filesystem root |
| `openForWriteFailsOnAnEmptyRoot` | A `File` of a `Dir` with an empty URL writes a file under the filesystem root |
| `listOfAnInvalidRootIsEmpty` | `entryInfoList` of an invalid root lists the filesystem root |
| `relativeFileUrlIsNotAValidRoot` | The root `file:notes` resolves against the current folder of the process |

Write the first two tests so that they fail today. The system volume of macOS is read-only, so a
call such as `mkdir("a")` fails with or without the bug. Use a relative path that points into the
temporary folder instead: the path of a `QTemporaryDir` with its first `/` removed, plus a new
name. With the bug, that folder appears. The test expects `false` and expects that the folder does
not exist. If the folder exists, the test removes it.

Code:

1. In the constructor of `LocalBackend`, keep `m_rootDir` only for a local file URL with an
   absolute path.
2. Add one private function that answers one question: is the root usable?
3. If the root is not usable, each of the nine operations returns `-1` at its start, with `errno`
   set to `EINVAL`. `exists` returns `false`.
4. If nothing calls `Backend::truncate`, remove it. Today nothing does.

Do not change the behavior for a valid root.

## Part A, step 2: an empty name does not act on the current folder

Branch: `reject-empty-name`.

This bug was found during the analysis for this plan. The owner did not ask for the fix. It is in
the plan because it can delete a folder that the caller did not name.

Tests first:

| Test | Bug that it catches |
|---|---|
| `rmdirOfAnEmptyNameKeepsTheCurrentFolder` | After `cd("sub")`, `rmdir("")` removes `sub` |
| `mkdirOfAnEmptyNameFails` | `mkdir("")` returns `true` and creates nothing, or creates the root |
| `removeAndRenameOfAnEmptyNameFail` | `remove("")` and `rename("", "x")` act on the current folder |

Code: in `src/dir.cpp`, the functions that change something return `false` for a name that cleans
to an empty path. These are `mkdir`, `rmdir`, `remove` and both names of `rename`. Listing and
`exists` keep their behavior, because an empty path means the current folder there.

## Part A, step 3: `SaveFile`, an atomic save

Branch: `add-save-file`.

The README maps each class to a Qt class. Qt writes a file atomically with `QSaveFile`, so the new
class is `SaveFile`.

```cpp
class SaveFile : public QIODevice
{
public:
    SaveFile(const Dir &dir, const QString &name, QObject *parent = nullptr);
    ~SaveFile() override;

    bool open(QIODevice::OpenMode mode) override;
    bool commit();
    void cancelWriting();
    QString fileName() const;
};
```

Behavior:

- `open` accepts `WriteOnly` only. It creates a temporary file in the same folder as the target.
  The name is `.<name>.<8 random hex digits>.tmp`. It opens the file with `O_CREAT | O_EXCL`.
- Writes go to the temporary file.
- `commit` writes the buffer, calls `fsync` on the file, closes it and renames it to the target
  name. Then it calls `fsync` on the folder. If one of these calls fails, `commit` removes the
  temporary file, sets the error string and returns `false`.
- `cancelWriting`, and a destructor with no `commit` before it, remove the temporary file. The
  target keeps its old content.
- The class does not create the folder of the target.

The rename goes through the backend. Add one operation to the backend interface for it, because
the two platforms differ:

- On desktop it is `::rename`, which replaces the target in one step.
- On Android it removes the target and then renames. That is two steps. A crash between them
  loses the target. Say so in the README.

Tests first:

| Test | Bug that it catches |
|---|---|
| `commitReplacesTheContent` | After a commit, the file holds the old text or a mix |
| `noTemporaryFileStaysAfterCommit` | A `.tmp` file stays in the folder after each save |
| `cancelKeepsTheOldContent` | A save that the caller cancels leaves an empty file |
| `destroyWithoutCommitKeepsTheOldContent` | A save that stops half-way leaves a short file |
| `commitFailsIfTheFolderIsGone` | The folder disappears during the save and `commit` returns `true` |
| `openRefusesReadModes` | `open(ReadWrite)` succeeds and reads the temporary file |

Documents to change in the same pull request:

- `README.md`: the table "Qt parity", the list of deferred items, and "Platform notes and
  limitations" for the Android behavior.
- The header `include/StorageKit/SaveFile.h` gets a doc comment that says what the class is.
- `CMakeLists.txt`: the new header and source.
- `CLAUDE.md`: add QtZettel to the list of projects that pin StorageKit. Its path is
  `external/storagekit`.

## Part A, step 4: move the submodule of QtZettel

Do this step in the QtZettel repository, after the three pull requests are merged.

1. Create the branch `bump-storagekit`.
2. In `external/storagekit`, fetch and check out the new commit of `main`.
3. Stage `external/storagekit` and commit: `build: StorageKit with SaveFile and root checks`.
4. Run `cmake --workflow --preset gate`.
5. Open the pull request.

## Part B: a `file://` root on Android

Do part B before the Android version of QtZettel. Version 1 does not need it.

Today `createBackend` on Android returns `SafBackend` for each URL, and `SafBackend` accepts only
the `content` scheme. A `Dir` on an app-private folder is not valid there.

Change:

1. Compile both backends on Android. On desktop, compile the local backend only, as today.
2. Give the six free functions of each backend their own names, for example in two namespaces.
   Today both files define the same names, so a build with both files does not link.
3. Add one function for each of the six that selects by the scheme of the URL: `file` goes to the
   local backend, `content` goes to SAF. On desktop each one calls the local backend.
4. Change the text "The capability model" in `README.md`, and the doc comment at
   `include/StorageKit/Dir.h:16-18`. Both say that a root on Android is a `content://` URI.

Tests:

- The desktop tests must pass with no change.
- On an emulator, make a `Dir` on `QStandardPaths::AppDataLocation`. Make a folder, write a file
  with `SaveFile`, read it and list it. Do the same on a SAF tree, to make sure that SAF still
  works.

The local backend has never been compiled for Android. It uses POSIX calls and Qt Core only, so
small fixes are likely.

## Found and not planned

The analysis found these points. They are not in this plan. The owner decides which of them get a
plan.

- `QIODevice::NewOnly` and `ExistingOnly` are not mapped. `WriteOnly | NewOnly` replaces a file.
- `Dir` drops `errno` and returns a `bool`. `entryInfoList` returns an empty list for an error
  and for an empty folder.
- `FileInfo` has no flag for a symbolic link. The local backend follows a link that leaves the
  root.
- Sorting by time and by size goes from small to large. `QDir` sorts the other way.
- StorageKit has no recursive remove and no copy. QtZettel builds both from the single calls.

## Report back

- The final API of `SaveFile`, and each difference from this plan.
- The commit of `main` that QtZettel must pin.
- For part B: what the Android build needed, and what ran on the emulator.
