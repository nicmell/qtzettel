# Phase 11: formats and index

## Goal

After this phase, the core no longer assumes that each file is a note. A registry names the formats
of the app, the store works on bytes, and the index holds documents of any format. The app looks
and behaves as before. These are steps 34 to 36 of version 2.

## Before you start

- Version 1 is merged. `main` holds the plans of version 2.
- The branch `phase-11-formats-and-index` starts from `main`, in the lane
  `.claude/worktrees/lane-b`.
- Decisions that apply: D22, D24, D25, D26 and D27.
- No mockup applies. No QML file changes, except for a renamed type or property.
- Types of version 1 that this phase changes, all in `src/core/`:
  - `FileNames` holds the only list of note extensions (`filenames.cpp:15`). `isNoteName()` and
    `isNoteExtension()` read it.
  - `NoteStore` reads and saves text. `Note` holds the text and a `NoteFile`: stamp, line ending,
    byte order mark, `lossless` and `mixedLineEndings`.
  - `NoteIndex` reads each note through `NoteStore` and `readMetadata()`, and writes the rows. Its
    tables are in `noteindex.cpp:34`. Each statement is `CREATE ... IF NOT EXISTS`, and the number
    `schemaVersion` is only a part of a fingerprint.
  - `textvariables.h` includes `frontmatter.h`, and `gitrepository.cpp` includes `textvariables.h`.

Rule of phases 11 and 12: no behavior changes, except where a step says so. The tests of version 1
pass with changes of names, of includes and of constructor arguments only. If another test needs a
change, stop and report it.

## Requirements

| ID | Requirement |
|---|---|
| FMT-01 | A format has an ID, a list of file extensions and a way to read its facts. The core names no format. One exception stays: a repository holds the properties of its new notes, which are `extension`, `defaultText` and the note `Welcome.md` |
| FMT-02 | A file belongs to the format of its extension, with letter case ignored. A file with no registered extension belongs to none |
| FMT-03 | A save of a file writes the bytes that the format gives. It never overwrites a change from outside the app |
| FMT-04 | The index holds one row for each file of a registered format |
| FMT-05 | If the way that a format reads its facts changes, the next scan reads only the files of that format again |
| FMT-06 | If the index file comes from another version of the app, the app deletes it and builds it again |
| FMT-07 | The index reads the content of a file only up to the limit of its format. A larger file gets its name as title, and stays in the list |

## Design

| Type | Where | Role |
|---|---|---|
| `DocumentFormat` | `src/core/documentformat.h` | What the core asks a format. An abstract class |
| `DocumentFacts` | `src/core/documentfacts.h` | What the index stores of one document |
| `FormatRegistry` | `src/core/formatregistry.{h,cpp}` | The formats of the app. It owns them |
| `MarkdownFormat` | `src/core/markdownformat.{h,cpp}` | The format of the notes. Phase 12 moves it |
| `FileStore` | `src/core/filestore.{h,cpp}` | `NoteStore` on bytes |
| `TextFile` | `src/core/textfile.{h,cpp}` | Decodes the bytes of a text file, and encodes them again |
| `DocumentIndex` | `src/core/documentindex.{h,cpp}` | `NoteIndex` with a format for each row |

### `DocumentFormat`

```cpp
// The file that a format reads for the index.
struct FactsSource {
  QString fileName;
  QDateTime modified;
  QIODevice &file;
};

// What the facts of a format can depend on, besides the file.
struct FactsContext {
  const RepositoryConfig &config;
  TitleSource titleSource;
};

class DocumentFormat {
public:
  virtual ~DocumentFormat() = default;
  // A stored name, such as "markdown". Never change it.
  virtual QString id() const = 0;
  // Lower case, with no dot. The first one is the extension of a new file.
  virtual QStringList extensions() const = 0;
  // D25: true for a format whose files are notes, with pin, bookmark and tags.
  virtual bool isNote() const { return false; }
  // The largest file whose content the index reads.
  virtual qint64 factsLimit() const = 0;
  // Two equal values mean that readFacts() gives the same facts for a file.
  virtual QByteArray factsVersion(const FactsContext &context) const = 0;
  virtual DocumentFacts readFacts(const FactsSource &source,
                                  const FactsContext &context) const = 0;
};
```

Rules:

- The worker thread of `Workspace` calls a format. Each function is `const` and holds no state, so
  the registry needs no lock.
- `readFacts` always gives facts. If the content is broken, the facts hold the file name as title.
- `factsVersion` of Markdown holds a version number, `uid_regex`, `excluded_tags` and the title
  source. Those are the parts of `fingerprintOf()` today.
- Later phases add functions to this class. Add none that this phase does not use.

### `DocumentFacts`

The fields that the index stores today for a note: `title`, `noteId`, `created`, `tags`, `authors`,
`attributes`, `pinned`, `bookmarked`, `links`, `headings`, `words`, `characters`, `preview` and
`text`. The last one is `NoteMetadata::plainText` of today.

- `NoteName`, `NoteAttribute` and `NoteHeading` move to this header. They lose no field.
- `NoteMetadata` becomes a `DocumentFacts` with the two fields that only the app reads: `images` and
  `readingMinutes`.
- `created` is optional here. If a format gives none, the index uses `modified`.
- `hasUriScheme()` moves from `notemetadata.h` to `linkresolver.h`. The index then includes no
  Markdown header, except through `MarkdownFormat`.

### `FormatRegistry`

| Function | Behavior |
|---|---|
| `add(std::unique_ptr<DocumentFormat>)` | Returns an error if a format has the same ID, or one of the same extensions |
| `formatOf(fileName)` | The format of the extension, or null. The extension is the text after the last dot |
| `format(id)` | The format with that ID, or null |
| `noteFormat()` | The format with `isNote()`. The app registers exactly one |

- `main.cpp` makes the registry, adds `MarkdownFormat` and gives the registry to `Workspace` as a
  `const FormatRegistry &`. It declares the registry before `Workspace`, so that the registry lives
  longer. `App` in `tests/appwindow.h` does the same.
- An error of `add` is a defect of the program: `main.cpp` logs it and stops with exit code 1.
- `FileNames::isNoteName()` and `isNoteExtension()` go away. Each caller asks the registry:

| Place | Question |
|---|---|
| `noteindex.cpp:182` and `:866` | Is there a format for the name? |
| `filenames.cpp:137` (`typedName`) | Is there a format for the old name? Then a typed name with no known extension keeps the old extension |
| `repositoryregistry.cpp:157` and `:374` | Is the extension one of `noteFormat()`? |
| `workspace.cpp:428` | Is there a format for the name? If not, it is an "other file" |
| `workspace.cpp:754`, `linkrouter.cpp:27` | Is the format a note format? |

`typedName()` and `createNote()` run in `NoteStore`, so the store takes the registry too. `LinkRouter`
gets it from `Workspace`.

### `qtzettel_add_format()`

A CMake function in `cmake/QtZettelFormats.cmake`. `CLAUDE.md` gets one line for it.

```cmake
qtzettel_add_format(csv
    SOURCES csvreader.cpp csvreader.h
    QML_URI QtZettel.Csv
    QML_FILES CsvView.qml
    ICONS table
    LIBRARIES Qt6::Concurrent)
```

- It makes the static library `qtzettel_<name>`, which links `qtzettel_core` publicly, and calls
  `qtzettel_checks` on it.
- With `QML_URI`, it also makes the QML module. The QML part links `qtzettel_base`, which phase 12
  adds. With no `QML_URI`, the library has no QML. Phases 12 and 13 use that form first.
- The option `QTZETTEL_FORMAT_<NAME>` (default on) leaves the format out. Markdown has no option.
- It records each format in a global property. At the end of the configure, a deferred call walks
  the `LINK_LIBRARIES` and `INTERFACE_LINK_LIBRARIES` of each format, through the targets of the
  project. If a format reaches another format or the target of the shell, the configure stops, and
  names both.
- The same call stops the configure if `qtzettel_core` links `md4c` or a format. This phase leaves
  that rule out, because `md4c` is still in the core. Phase 12 turns it on.

### `FileStore` and `TextFile`

`FileStore` is `NoteStore` with these changes. The other functions stay.

| Today | After |
|---|---|
| `read(path)` gives a `Note` | `read(path)` gives `FileContent`: `bytes` and `FileStamp` |
| `save(path, text, NoteFile)` | `save(path, bytes, FileStamp)`. Same check for an outside change, same conflict copy |
| `createNote(NewNote, text)` | `create(folder, fileName, bytes)`. It takes the first free name, and returns the path |
| `NoteStamp` | `FileStamp` |

- `create` never replaces a file. It makes the final name with `NewOnly`, which fails if a file is
  there. Then it writes the bytes with `safeWrite()` over that empty file. If `NewOnly` fails
  because the name is there, it takes the next free name, 100 times at most. No test covers a file that
  appears between the list of the folder and the write: a test cannot make that moment.
- `TextFile` holds `lineEnding`, `byteOrderMark`, `lossless` and `mixedLineEndings`.
  `decodeText(bytes)` gives a text with LF line ends and its `TextFile`. `encodeText(text, file)`
  gives the bytes.
- The refusal of a file that is not lossless moves into `encodeText`, with its message. It returns
  that error for a `TextFile` that is not lossless, and each caller gets it. The test
  `fileThatASaveCannotKeepOpensReadOnly` moves to `tst_textfile` with its name and its rows. It makes
  sure that `encodeText` refuses each row.
- The name and the default text of a new note stay where the worker of `Workspace` can reach them:
  `newNoteName()` of `FileNames`, and a function `newNoteText()` next to `MarkdownFormat`.
- A core function `createNote(FileStore &, NewNote, RepositoryProperties, now)` sits next to
  `newNoteText()`. It takes the free name first, fills in `$filename$` of the default text with that
  name, and then calls `create`. The worker and the four tests of a new note in `tst_filestore` call
  it in place of `FileStore::createNote`.

Decided by the lead on 2026-12-17, when step 35 stopped: these tests of version 1 change more than a
name. The tests of a new note call `createNote()` of the core. The tests of a save pass the bytes of
`encodeText()` and the stamp of `FileContent`. Each keeps its name, its rows and its checks.
- `textvariables` splits. `replaceVariables()` with `TextVariables` stays in the core. The part with
  `NoteVariables` and `variableValue()` goes to `notevariables.{h,cpp}`, which phase 12 moves.

### `DocumentIndex`

- `notes` becomes `documents`, with two more columns: `format TEXT NOT NULL` and
  `facts_version BLOB NOT NULL`. `notes_fts` becomes `documents_fts`. The column `note` of the
  detail tables becomes `document`.
- `facts_version` is the SHA-256 of `factsVersion()`, cut to 8 bytes.
- `PRAGMA user_version` holds the version of the schema, which is 4. At the open, if the file has
  tables and another version, close the connection, delete the file and make a new one. The
  fingerprint row of the table `settings` goes away, and the table with it.
- A row is unchanged if its size, its time, its format and its `facts_version` are the same.
- A file over `factsLimit()` gets a row with its file name as title, empty text and no details. The
  index does not open the file.
- `factsLimit()` of Markdown is 16 MiB. In version 1, the scan of one 200 MB note took 23 s and
  5.7 GB of memory. This is a change of behavior that the user can see: such a note shows its file
  name, and the search does not find its text. It still opens.
- The index reads a file through one `StorageKit::File`, and gives it to the format as the
  `QIODevice`. It takes the stamp before it reads.
- `IndexedNote` becomes `IndexedDocument` with a field `format`.

## Steps

Each rename is a commit of its own, with no other change, before the step that needs it. The
commit says "rename" in its subject. The step that follows it ticks `TODO.md`.

### Step 34: formats

Build `DocumentFormat`, `DocumentFacts`, `FormatRegistry`, `MarkdownFormat` and
`qtzettel_add_format()`. Move the callers to the registry.

Tests in `tests/tst_formatregistry.cpp`, with two small formats of the test:

| Test | Bug that it catches |
|---|---|
| `secondFormatWithAnExtensionIsRefused` | Two formats take `csv`, the last one wins, and nobody sees it |
| `extensionMatchesInAnyCase` | `FOTO.PNG` of a camera has no format |
| `nameWithNoExtensionHasNoFormat` | A file with the name `csv` counts as a CSV file |
| `renameKeepsTheExtensionOfEachFormat` (in `tst_filenames`) | The user types `data` for `data.csv`, and the file loses its extension |

Test of the build, in `tests/cmake/`: a project of four lines with two formats, where one links the
other. The test `format-links-a-format` configures it, and passes if the configure fails with the
names of both. Bug: the check walks only the direct links, or never runs.

### Step 35: `FileStore`

Two commits before it: the rename `NoteStore` to `FileStore`, and the split of `textvariables`.

Tests in `tests/tst_filestore.cpp` (from `tst_notestore.cpp`) and `tests/tst_textfile.cpp`. The tests
of line ends and of byte order marks move to the second file.

| Test | Bug that it catches |
|---|---|
| `bytesOfAnImageStay` | A read and a save of a PNG file turn its `0D 0A` into `0A`, and the image breaks |
| `copyOfAFolderSkipsItsLinks` | A copy of a folder with a link `loop -> .` descends until `ELOOP`. Known from the review of phase 7 (`copyTree`) |

### Step 36: index version 4

This step is hard: it deletes a file of the app and changes a stored format.

One commit before it: the renames in the index and its tests (`tst_noteindex` becomes
`tst_documentindex`).

| Test | Bug that it catches |
|---|---|
| `indexOfVersion3IsBuiltAgain` | The app of version 2 opens the index of version 1: the list is empty, with an SQL error. The test makes the old file with the SQL of version 3, which it holds as text |
| `newFactsVersionReadsOnlyItsFormat` | A new version of the CSV facts reads 10,000 notes again. The test counts the reads of a format of its own |
| `fileOverTheLimitIsNotRead` | The scan reads a 200 MB file into memory. The test uses a format with a limit of 10 bytes and counts its reads |
| `fileOverTheLimitStaysInTheList` | A large note goes away from the list |
| `fileThatChangesItsFormatIsReadAgain` | An extension goes from one format to another in a new version of the app, and the rows keep the facts of the old format. The test scans one file with two registries that give `txt` to different formats |

Then run `bench_core` and compare with the table "Measures" of README.md. If the first scan of
10,000 notes takes more than 10% longer than 3.6 s, find the cause before the report.

## Traps

- `CREATE TABLE IF NOT EXISTS` never changes a table that exists. Only the delete of the file does.
- SQLite keeps `-journal` next to the index. Delete it with the index file.
- The delete of the index must run on the worker thread, before the connection opens.
- `state/<id>.sqlite` is not the index. The app cannot build it again. Do not touch it in this phase.
- Each test program that makes a `Workspace`, a `NoteStore`, a `NoteIndex` or a `RepositoryRegistry`
  needs a registry. Put one function `noteFormats()` in a new file `tests/noteformats.h`. Do not put it in
  `testhelpers.h`: programs that need no format include that file, such as `tst_gitrepository`.
- `noteFormat()` returns the only note format. Do not ask for the ID `markdown` in the core.
- `-Weverything` warns for a class with virtual functions and no out-of-line one. Define the
  destructor of `DocumentFormat` in a `.cpp` file.

## Out of scope

- CSV, PDF and images. This phase registers Markdown only.
- A split of the libraries: Markdown stays in `qtzettel_core` until phase 12.
- The names in `src/app/`, such as `Workspace::notePath`. Phase 12 changes them.

## Report back

- The final form of `DocumentFormat`, `DocumentFacts`, `FactsSource` and `FactsContext`.
- The functions of `FileStore`, `TextFile` and `DocumentIndex` with their new names.
- The arguments of `qtzettel_add_format()`, for phases 12 and 13.
- The numbers of `bench_core` before and after.
- Each test that needed more than a new name, an include or a constructor argument.
- The surface that phases 12 and 13 use.
