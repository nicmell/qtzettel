# Phase 13: CSV data

## Goal

After this phase, the app has a library that reads, changes and writes CSV files. An untouched line
of a file keeps its bytes. A sync merges two changed copies of a table row by row. Nothing of this
shows in the app yet. These are steps 40 to 42a of version 2.

## Before you start

- Phase 11 is merged. The branch `phase-13-csv-data` starts from `main`, in the lane `lane-b`.
- Phase 12 runs at the same time in the main checkout. It moves files of `src/app/` and the Markdown
  files of `src/core/`. This phase works in `src/formats/csv/`, `src/core/gitrepository.*`,
  `src/core/syncservice.*`, `src/core/documentformat.h` and the tests of those files. The merge of
  `origin/main` can meet conflicts in `src/app/main.cpp`, `tests/appwindow.h`, `tests/CMakeLists.txt`
  and `TODO.md`. Keep both sides.
- Phase 12 moved the Markdown files to `src/formats/markdown/` in its step 37 (2a80c71, not on `main`
  yet). Its merge also meets the root `CMakeLists.txt`, which adds `src/formats/markdown` after
  `src/core`, and `cmake/QtZettelFormats.cmake`, which gives each format its folder as a public include
  folder and stops the configure if the core links md4c. After that merge, a test that calls
  `noteFormats()` links `qtzettel_markdown`, such as `tst_gitrepository` and `tst_syncservice`. Phase 12 has
  the function `qtzettel_markdown_test(name)` for it.

### Surface of phase 11

The lead wrote this section from the reports of phase 11 (pull request #25, merged as 9ebf122).

- `DocumentFormat` (`src/core/documentformat.h`): `id()`, `extensions()`, `isNote()`, `factsLimit()`,
  `factsVersion(const FactsContext &)` and `readFacts(const FactsSource &, const FactsContext &)`.
  `FactsSource::file` and `FactsContext::config` are pointers. Each function is `const` and holds no state.
- `DocumentFacts`: `created` is an invalid `QDateTime` when a format gives none.
- `FormatRegistry`: `add()` returns `std::expected<void, QString>`. `formatOf(name)`, `format(id)` and
  `noteFormat()`.
- `qtzettel_add_format(<name> [REQUIRED] SOURCES … LIBRARIES …)`: the libraries link privately. The
  library links `qtzettel_core` publicly. The option `QTZETTEL_FORMAT_<NAME>` is on by default.
- `FileStore(root, formats, clock)`: `read(path)` gives `FileContent { bytes, stamp }`,
  `save(path, bytes, FileStamp)`, `create(folder, fileName, bytes)`.
- `TextFile` (`src/core/textfile.h`) decodes and encodes the text of a note. The CSV module has its own
  `csvencoding.h`, because D32 has encodings that `TextFile` does not have.
- The index stores the facts of each format with `factsVersion()`. A file over `factsLimit()` gets its
  file name without the extension as title, and the index does not open it.
- `SyncContext` is in `src/core/syncservice.h`, with `clock`. `GitRepository::sync(options, …)` has no
  registry yet.
- Tests: `tests/noteformats.h` holds `noteFormats()`, a registry with Markdown only, and
  `TestFormat(id, extensions)`.
- The contract is `plans/csv/csv-in-qtzettel.md`. Read it in full first. It is the owner of each rule
  on CSV, and this plan does not repeat them. The specification of Table Tool is in the same
  folder. You do not need it.
- Decisions that apply: D29, D30, D31, D32 and D40.
- Work from the plans only. Do not read the source of Table Tool or of another CSV library.

## Requirements

The sections "Format", "Reading", "Editing and writing", "Merge of two devices", "Convert" and
"Facts for the index" of the contract. The criteria C01 to C31, C33 and C35 to C48.

## Design

The library is `qtzettel_csv`, made with `qtzettel_add_format(csv SOURCES ...)` and no `QML_URI`.
It links Qt Core and `qtzettel_core` only.

| Type | Role |
|---|---|
| `CsvFormat` | The five parts of the format of a file: an `enum class` for each one |
| `csvencoding.h` | `decode(bytes, encoding)` and `encode(text, encoding)`, with the table of Windows-1252 |
| `CsvReader` | Splits a decoded text into records and fields, or gives an error with its place |
| `CsvDetector` | Finds the `CsvFormat` of the bytes of a file |
| `CsvTable` | The open table: records, edits, and the text of the file |
| `CsvTableModel` | A `QAbstractTableModel` over a `CsvTable`, with undo and redo |
| `CsvFileMerge` | Merges three versions of a file |
| `CsvDocumentFormat` | The `DocumentFormat` with the ID `csv` |

### `CsvReader`

```cpp
// The text of one field in the decoded file, with its quotes.
struct CsvField {
  qsizetype start = 0;
  qsizetype length = 0;
};

struct CsvError {
  enum class Kind { Encoding, OpenQuote, StrayQuote };
  Kind kind;
  // From 1, with the header as record 1.
  qsizetype record;
  qsizetype field;
};
```

- It walks the text one time and calls a function for each record, with the record, its fields and
  the length of its line end. The detector stops it after 5 records.
- It copies no text. `valueOf(QStringView field, CsvQuotes)` gives the value of a field.
- Each place is an offset into the decoded `QString`. The table keeps that string.

### `CsvDetector`

`detect(QByteArrayView bytes)` gives a `CsvFormat`. The candidates are a `constexpr` table in the
order of the contract. Make sure of the UTF-8 on the whole file, not on its start: a cut at 1 MiB can
split a character, and a wrong byte can come later.

### `CsvTable`

- It keeps the decoded text of the file as `m_source`, and a list of records. A record is either a
  part of `m_source` (start, length, length of the line end), or a `QString` with its raw text and a line
  end of its own.
- An edit turns one record from the first form into the second: it joins the raw text of the fields, with
  their quotes. Do not keep a list of fields: one column command on 100,000 rows makes 1.2 million strings.
  So `text()` is the join of the records, and an untouched record gives its part of
  `m_source`.
- The fields of a record are read on demand. Keep the fields of the last 256
  records in a cache, so that a scroll does not read a record for each cell.
- `bytes()` gives the encoded file. The table does not keep the bytes of the read.
- At the read, the table makes sure that the encoding gives the bytes back. If not, `isWritable()`
  is false, with a message.
- An edit returns `std::expected<void, CsvRefusal>`. The refusal holds the message for the user.
- Functions: `setValue`, `insertRows`, `removeRows`, `moveRows`, `insertColumns`, `removeColumns`,
  `moveColumns`, `paste` and `converted(CsvFormat)`. Each one gives its inverse as a `CsvChange`, for
  the undo.

Memory for 100,000 rows with 12 columns and 10 MB of text: 20 MB for the text in UTF-16, and 24 bytes
for each record. Do not keep a `QString` for each cell.

### `CsvTableModel`

- `rowCount` leaves out the header if it is on. `headerData` gives its title or its letter.
- Roles: `display` (the value), `edit` (the value), `number` (bool, for the alignment) and
  `missing` (bool, for a cell after the end of a short record).
- `setData` gives false if the table refuses the value, and emits `refused(message)`.
- It owns the undo history: a `QUndoStack` is in Qt Gui, so use two lists of `CsvChange`. Undo and
  redo emit the matching `rowsInserted`, `rowsRemoved`, `rowsMoved` or `dataChanged`. A reset of the
  model for an edit is wrong: it loses the place of the scroll.
- Each command returns the rows or the columns that the view selects after it.

### `CsvFileMerge`

`merge(ancestor, ours, theirs)` takes the bytes of three versions and gives the merged bytes, or
`std::nullopt` for "keep both files". The section "Merge of two devices" of the contract has the
rules, and each one has a reason: do not make them simpler. The first version of these rules lost rows that stood
next to each other.

- Find the common records with the algorithm of Myers on the hashes of the records. Cut the equal
  records at the start and at the end first. If the difference is more than 20,000 records, return
  `std::nullopt`.
- The result keeps the encoding and the byte order mark of the local file.
- If several changes at one place give the same difference, such as one of three equal rows removed, always take
  the first place. Both sides then give one answer.

### The merge in the sync

Today `mergeCommit()` in `gitrepository.cpp` gives each file to libgit2, with the rule that the local
lines win. A line that the remote changed and that stands next to a local change is lost with no
message.

```cpp
// The versions of a file that both sides changed or added.
struct FileVersions {
  // None when both sides added the file.
  std::optional<QByteArray> ancestor;
  QByteArray ours;
  QByteArray theirs;
};

struct MergedFile {
  QByteArray bytes;
  // True when the sync also writes `theirs` as a conflict copy.
  bool keepsTheirs = false;
};

// In DocumentFormat. None: the sync merges the file by lines.
virtual std::optional<MergedFile> merged(const FileVersions &versions) const;
```

- The default is `std::nullopt`. So the merge of a note does not change.
- `CsvDocumentFormat` calls `CsvFileMerge`. For "keep both files" it gives the local bytes with
  `keepsTheirs`.
- `GitRepository` gets a `const FormatRegistry &`, through `SyncContext`. `merged()` runs on a thread
  of the sync: it holds no state, as each function of a format.
- In `mergeCommit()`, after `resolveConflicts()`: find the merge base of the two commits. Make the diff
  of its tree with each side, with `git_diff_find_similar()` and its default threshold. libgit2 finds renames
  in a merge too, so a comparison by path alone misses a renamed file, and its rows merge by lines.
- A file counts if both diffs have a delta from its path in the base, the content changed on both sides,
  and neither side removed it. Its place in the merged index is the new path, if one side renamed it. If the
  two sides gave it two names, the rule of today stays.
- If the format gives a `MergedFile` for it, write the bytes as a blob and put it into the merged index in
  place of the entry.
- A merge driver of libgit2 does not work here: with `GIT_MERGE_FILE_FAVOR_OURS`, libgit2 ignores each driver
  (`merge_conflict_resolve_contents` in its `merge.c`).
- The conflict copy gets the name of `FileNames::conflictCopyName()`, and a free name in the merged
  index. It is an entry of the same merge commit, so the other device gets it too.
- If both sides added a file with one path and other bytes, libgit2 leaves a conflict with no ancestor, and
  `resolveConflicts()` keeps the local file. Ask the format there first, with no ancestor. Else the file of the
  other device goes out of its folder with no message.
- If the merge base does not exist, each file that both sides have is such a file.
- The time in the name comes from `SyncContext::clock`.
- `GitSyncResult` gets the list of the files that a format merged, and `SyncService` writes one line for
  each one into the log. The conflict copy is in the log already, as a received file.

### `CsvDocumentFormat`

- ID `csv`, extensions `csv` and `tsv`, `factsLimit()` 16 MiB, `isNote()` false.
- The facts follow the contract. The facts read the bytes in one go, with the detection.
- This phase does not register it in `main.cpp`. Phase 14 does.
- The sync of the app has a registry with Markdown only, so it merges CSV files by lines until phase
  14. The tests of this phase give `GitRepository` a registry with both formats.

## Steps

### Step 40: reader and detector

Tests in `tests/tst_csvreader.cpp` and `tests/tst_csvdetector.cpp`, each with one data row
for each criterion. A row gives the bytes and the expected cells, written by hand.

| Test | Criteria | Bug that it catches |
|---|---|---|
| `readsRecords` | C09, C10, C11, C15, C17, C18 | A quote, a line end or an empty line gives the wrong cells |
| `errorNamesItsPlace` | C13, C14, C16 | The error says another row, or the rows after the error show |
| `detectsTheFormat` | C01 to C05, C12, C40 | A table opens as one column |
| `detectsTheEncoding` | C06, C07, C08 | `è` shows as another character, or the first title has an invisible character |
| `detectionDoesNotReadTheLocale` | none | Two devices read one file in two ways. The test runs the detection under `QLocale::setDefault` of Chinese and of Italian |
| `scoreCountsOnlyFiveRecords` | none | A long quoted text at row 6 changes the separator |

### Step 41: table and writer

This step is hard: it writes files of the user.

Tests in `tests/tst_csvtable.cpp`.

| Test | Criteria | Bug that it catches |
|---|---|---|
| `fileWithNoEditKeepsItsBytes` | C19, C07, C08 | An open and a save change the file. One row for each file of step 40, and one with mixed line ends |
| `cellSetToItsOwnValueKeepsTheBytes` | none | The writer gives a field another form. It sets each cell of these files to the value that it has |
| `editChangesOneRecord` | C20, C21, C24 | A change of one cell writes other lines in a new form |
| `newRecordTakesTheLineEndOfItsPlace` | C25 | A new row in a CR LF file ends with LF, or joins the last row |
| `columnCommandLeavesShortRecords` | C47 | A new column fills each short row of the file |
| `lastRecordMovesUpWithALineEnd` | none | The last record has no line end. After a move up, two rows are one |
| `valueThatDoesNotFitIsRefused` | C22, C23 | The file reads back with one more column, or `中` becomes `?` |
| `quotedLineBreakStaysInItsCell` | none | An edit in a record with a line break in a field cuts the record |
| `convertWritesEachRecordFull` | C33 | The copy has a decimal sign of the old format, or short rows |
| `convertChangesNoText` | none | `1.2.3` or `00012` changes with the decimal sign |

### Step 42: model

Tests in `tests/tst_csvtablemodel.cpp`, with a `QAbstractItemModelTester` in each one.

| Test | Criteria | Bug that it catches |
|---|---|---|
| `rowGoesUnderTheSelection` | C26 | The new row goes to the end |
| `columnGoesFirstWithNoSelection` | C27, C28 | The letters stay with the old columns, or `AA` is missing |
| `copyPutsASpaceForATab` | C29 | A pasted row has one more column |
| `pasteMakesItsColumns` | C30 | The values after the last column are lost |
| `undoPutsDeletedRowsBack` | C31 | Rows 3 and 5 come back at rows 3 and 4 |
| `deleteSelectsTheColumnAtItsPlace` | none | After a delete of the last columns, no column is selected, or one out of the table |
| `renamedColumnShowsItsTitle` | none | A rename of a column changes the file, but the header shows the old title |
| `movedItemKeepsItsPersistentIndex` | none | A move signal names a wrong destination that Qt accepts, such as one more on a move down, so the view shows the row or the column at another place |
| `missingCellSignalsItsChange` | none | After a delete or a move of a column, a cell of a short record changes from missing to present with no `dataChanged` |
| `undoAfterEachCommandGivesTheFileBack` | none | One inverse is wrong. The test runs 200 random commands with a fixed seed, then undoes them all, and compares the bytes |

### Step 42a: merge in a sync

This step is hard: a sync changes files of the user on two devices.

Tests in `tests/tst_csvfilemerge.cpp`, and in `tests/tst_gitrepository.cpp` with two clones.

| Test | Criteria | Bug that it catches |
|---|---|---|
| `mergesBothChanges` | C35, C36, C37, C42, C45 | A change that stands next to another one is lost, a deleted row comes back, or two rows become one. One data row for each criterion |
| `sameRowAddedOnBothSidesStaysOnce` | none | The same import on two devices gives each row two times |
| `unclearMergeKeepsBothFiles` | C38, C41, C43, C44 | The merge mixes rows of two widths, or drops a cell with no message. One data row for each criterion, and one for a changed separator |
| `randomMergesLoseNoText` | none | A pair of changes that nobody thought of. It makes 2,000 pairs with a fixed seed on tables of 1 to 9 rows: edits, new rows, deletes, moves and columns. Each new text has a name of its own. The merge keeps both files, or each new text of each side is in the result one time |
| `recordWithALineBreakStaysWhole` | C39 | The merge cuts a record in the middle of a field |
| `mergeWithItselfChangesNothing` | none | `merge(a, b, a)` is not `b`. One row for each file of step 40 |
| `syncOfTwoDevicesKeepsBothRows` (`tst_gitrepository`) | C35, C37 | The sync does not call the format |
| `renamedFileMergesItsRows` (`tst_gitrepository`) | C46 | The merge looks for the file by its path, and the rows merge by lines |
| `conflictCopyArrivesOnBothDevices` (`tst_gitrepository`) | C38, C48 | The remote version is in the history only. One data row for a changed file, and one for a file that both devices added |
| `notesMergeByLines` (`tst_gitrepository`) | none | The new code changes the merge of notes |

## Traps

- `QStringDecoder` of UTF-8 skips a byte order mark by default. Use
  `QStringConverter::Flag::ConvertInitialBom`, or cut the mark yourself, so that the table can write it
  again.
- `QStringDecoder::Latin1` is ISO-8859-1. It never fails, so it comes last.
- A UTF-16 file with an odd number of bytes, or with half of a surrogate pair, does not give its bytes
  back. It opens read-only.
- `QString::split` and `QTextStream` treat U+2028 or a single CR in their own way. Walk the text by
  character.
- A CR at the end of a chunk can be the first half of CR LF. Read the text in one go.
- `QAbstractItemModel::beginMoveRows` takes a destination before the move. For a move down by one,
  the destination is the row plus 2.
- A merge can have several bases. `git_merge_base()` gives one of them, and that is enough here.
- A UTF-16 file is binary for libgit2. Its merge keeps the local file, until the step above replaces it.
- `git_index_add()` takes a `git_index_entry` with the ID of the blob, its mode and its path. Keep the
  mode of the local entry.
- The merged index is in memory. `git_index_add_bypath()` does not work on it.

## Out of scope

- The grid, the format bar and the commands in the app. Phase 15.
- A registration of the format. Phase 14.
- A merge by rows for other formats.

## Report back

- The functions of `CsvTable` and `CsvTableModel`, for phase 15.
- The final form of `DocumentFormat::merged()`.
- Time and memory for a file of 100,000 rows with 12 columns: read, first edit, save. The target of
  version 2 for the open is 1 s, with the view.
- The time of a merge of that file with one change on each side.
- Each rule of the contract that the code does not follow, with its reason.
