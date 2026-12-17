# Phase 12: Markdown module and shell

## Goal

After this phase, Markdown is a format like any other. It has its own library and its own QML
module. The shell shows a document through a contract, and names no format. The app looks and
behaves as before. These are steps 37 to 39 of version 2.

## Before you start

- Phase 11 is in review. The branch `phase-12-markdown-module` starts from its tip, in the main
  checkout. The fixes of phase 11 come from `main`: before each step, run `git fetch origin`, and
  merge `origin/main` if it has new commits.
- Phase 13 runs at the same time in the lane `lane-b`. It works in `src/formats/csv/`, in
  `src/core/gitrepository.*` and in `src/core/syncservice.*`. Do not change those files here. Both
  phases add functions to `src/core/documentformat.h`, and both change `tests/tst_syncservice.cpp`,
  `tests/appwindow.h` and `main.cpp`. Keep both sides in the merge.
- Decisions that apply: D22, D23, D25, D26 and D27.
- The rule of phase 11 applies: no behavior changes. A test of version 1 changes its names, its
  includes, its constructor arguments and its link libraries only. One more change is allowed in step 38:
  a fixture gets a `NoteSession` next to its `Workspace`, and reads the text of the note from it. If
  another test needs a change, stop and report it.
- Phase 11 gives `DocumentFormat`, `DocumentFacts`, `FormatRegistry`, `FileStore`, `TextFile`,
  `DocumentIndex` and `qtzettel_add_format()`. The section "Surface of phase 11" gives their final form.

### Surface of phase 11

The lead wrote this section from the reports of the coders of phase 11, at 7529854.

- `DocumentFormat` (`documentformat.h`): `id()`, `extensions()`, `isNote()`, `factsLimit()`,
  `factsVersion(const FactsContext &)` and `readFacts(const FactsSource &, const FactsContext &)`.
  `FactsSource::file` and `FactsContext::config` are pointers, because clang-tidy forbids members that
  are references.
- `DocumentFacts` (`documentfacts.h`): `created` is an invalid `QDateTime` when a format gives none.
  `NoteMetadata` inherits `DocumentFacts`, and its `plainText` is `text`.
- `FormatRegistry`: `add()` returns `std::expected<void, QString>`. `formatOf(name)`, `format(id)`,
  `noteFormat()`, which can be null.
- `MarkdownFormat` (`markdownformat.{h,cpp}`, in the core): the ID `markdown`, `md` first, a limit of
  16 MiB. The same file holds `NewNote { folder, title, std::optional<QString> text }` and
  `createNote(FileStore &, const NewNote &, const RepositoryProperties &, const QDateTime &now)`. It takes
  the free name first, fills in `$filename$` of the default text with it, then calls `FileStore::create`.
  There is no `newNoteText()`. `src/app/workspace.h` includes `markdownformat.h` for `NewNote`. Step 37
  moves the file to the Markdown library, so `createDocument(NewDocument)` must take that include out of
  the shell.
- `DocumentFormat::newFile(request)` must keep the rule of `createNote()`: the text names the file that
  is made. So the name in `$filename$` is the free name, not the first choice.
- `TextFile` (`textfile.h`): `decodeText(QByteArrayView)` gives `DecodedText { text, file }`.
  `encodeText(QStringView, TextFile)` gives `std::expected<QByteArray, QString>`, and refuses a file
  that is not lossless.
- `FileStore(root, formats, clock)`: `read(path)` gives `FileContent { bytes, stamp }`.
  `save(path, bytes, FileStamp)`, `create(folder, fileName, bytes)`. `copy` skips symbolic links.
- `src/app/workspace.h`: `NoteFile` is `struct NoteFile : TextFile { FileStamp stamp; }`. The worker
  reads and saves a note through `readText` and `saveText`.
- `DocumentIndex` (`documentindex.{h,cpp}`): `updateDocument`, `documentsIn`, `allDocuments` and
  `documentAt`. `bookmarkedNotes` and `noteWithId` keep their names. `IndexedDocument::format` holds
  the ID of the format. `DocumentOrder` and `SearchResult::document` are the new names.
- `qtzettel_add_format(<name> [REQUIRED] SOURCES … LIBRARIES …)`: `REQUIRED` is the form of "Markdown
  has no option". `LIBRARIES` link privately. It has no QML part yet.
- Tests: `tests/noteformats.h` holds `noteFormats()`, `TestFormat(id, extensions)` and `idOf()`.
  `IndexFixture::openIndex(const FormatRegistry &, TitleSource)`.
- The fixes of the review of phase 11 come through `origin/main`. They change messages of
  `encodeText`, `FileStore::create` and the copy of a symbolic link.

### Facts of the code that this phase depends on

| Fact | Where |
|---|---|
| `Workspace` emits `aboutToChangeNote` before it queues the work that replaces or moves the open note. The editor saves in that signal, so its save runs first on the one worker thread | `workspace.cpp:1207`, and 7 more places |
| `EditorController::takeNote()` saves once more, for the text that the user typed after that signal | `editorcontroller.cpp:474` |
| A close of the window calls `NotePane.leave()` from QML | `Main.qml:51` |
| `~Workspace` waits for its pool, so a queued save still runs | `workspace.cpp:1004` |
| `EditorController` has no destructor that saves | `editorcontroller.h` |
| A save of a note of a repository that closed goes through a store of its own | `workspace.cpp:670` |
| Two saves can be on their way at once. The second one finds the stamp of the first one on the worker thread (`baseOf`). The task tap finds its older stamps there too (`earlier`) | `workspace.cpp:591`, `:639` |
| `afterSync`, `refresh` and a pin of the open note read it again with `reloadNote()` | `workspace.cpp:1184`, `:1332`, `:1697` |
| `SyncController` starts the sync after a save from the signal `noteSaved` | `synccontroller.cpp:82` |
| The snippets belong to the app, not to a repository | `workspace.cpp:1583` |
| `MarkdownDocument` is the name of the parsed text in `markdowndocument.h`. Do not use it for another type | `markdowndocument.h:106` |

## Requirements

| ID | Requirement |
|---|---|
| MOD-01 | A format is one library with one QML module. It depends on the core and on the base only |
| MOD-02 | The shell names no format. It asks the registry for the view of a document and loads it by its URL |
| MOD-03 | If a format leaves the build, the app starts and shows the files of that format as other files |
| MOD-04 | Text that the user typed reaches its file at each of these: a switch to another document of any format, a close of the document, a rename, a move, a delete, a pin, a bookmark, a task tap, a sync, a switch of repository, a close of the window |
| MOD-05 | The bar of a document shows only the actions that its format gives. The right panel shows only the tabs that its format gives |

## Design

### Targets

| Target | Folder | QML module | Links |
|---|---|---|---|
| `qtzettel_core` | `src/core/` | none | Qt Core, Sql, Network, Concurrent |
| `qtzettel_base` | `src/base/` | `QtZettel.Base` | `qtzettel_core`, Qt Quick, QtUiLib |
| `qtzettel_markdown` | `src/formats/markdown/` | `QtZettel.Markdown` | `qtzettel_base`, md4c |
| `qtzettel_ui` | `src/shell/` | `QtZettel` | `qtzettel_base` |
| `qtzettel_formats` | `src/app/formats.{h,cpp}` | none | Each format of the build, with its plugin |
| `QtZettel` | `src/app/main.cpp` | none | `qtzettel_ui`, `qtzettel_formats` |

- `qtzettel_formats` has one function, `addFormats(FormatRegistry &, FormatViews &)`. `main.cpp`,
  `tests/appwindow.h` and `bench_core` call it. It is the only place that names each format.
- `qtzettel_formats` links the plugin target of each module publicly. Without the plugin, the
  program links, and the load of the view fails at run time with "No such file or directory"
  (measured on 2026-12-16 with Qt 6.12.0).

### What goes where

| Target | Types and files |
|---|---|
| Core | What is there now, less the rows below. `linkresolver`, `searchquery` and `htmlentities` stay: the index uses them. The enum of the link formats goes into a header of its own, `linkformat.h` |
| Markdown, with no QML | `markdowndocument`, `markdownparser`, `frontmatter`, `notemetadata`, `notevariables`, `linkformatter`, `tasks`, `textops`, `triggerdetector`, `snippetstore`, `markdownformat` |
| Markdown, for QML | `EditorController`, `EditorActions`, `MarkdownHighlighter`, `NoteDocumentModel`, `RichTextWriter`, `LinkRouter`, `OutlineModel`, `PickerModel`, `SnippetModel`, `codefont`, and the new `NoteSession` |
| Markdown, QML files | `MarkdownView`, `NoteEditor`, `EditorToolbar`, `TextBlock`, `CodeBlock`, `TableBlock`, `ImageBlock`, `SnippetsPage`, and the new `NoteView`, `OutlinePanel`, `TagsPanel`, `NoteInformation` and `MarkdownConfigurationSection` |
| Base | `Workspace`, `WorkspaceModel`, `AppConfiguration`, `NoteLinkModel` (as `DocumentLinkModel`), `BacklinkModel`, and the new `FormatViews`, `DocumentSaver`. QML: `DocumentView`, `DocumentPanel`, `DocumentAction`, `AdaptiveDialog`, `ConfirmDialog`, `IconButton`, `BacklinksPanel` |
| Shell | All the other files of `src/app/`. `NotePane` becomes `DocumentPane`. `OpenNote` becomes `OpenDocument`, with the parts that each document has |

`imagePathOf`, `imageFilesOf` and their helpers in `workspace.cpp` belong to Markdown.

### `Workspace`

It keeps the repositories, the current folder, the path of the open document, the queue and the
index. It loses each text of a note.

| Today | After |
|---|---|
| `notePath`, `noteTitle`, `noteChanged`, `aboutToChangeNote`, `notesChanged` | `documentPath`, `documentTitle`, `documentChanged`, `aboutToChangeDocument`, `documentsChanged` |
| none | `documentFormat`: the ID of the format of the open document |
| `noteLoad()` | `documentLoad()`, with the same rule |
| `note()`, `noteText`, `toggleTask`, `saveNote`, `setEditorState` | Gone. `NoteSession` has them |
| `changeFrontmatter(paths, change)` | `setMark(paths, mark, on)` with `Mark::Pinned` and `Mark::Bookmarked`. It emits `aboutToChangeDocument` first, as today. The worker asks `DocumentFormat::withMark(bytes, mark, on)` for the new bytes |
| `createNote`, `createFleetingNote` | `createDocument(NewDocument)` with `formatId`, `folder` and `title`. An empty title makes a name from the clock. The worker asks `DocumentFormat::newFile(request)` for the name and the bytes |
| `newNoteName(title)` | `newFileName(formatId, title)`, for the name that the dialog shows |
| `addNote(note, text)` | `addFile(folder, fileName, bytes)` |
| `snippets`, `saveSnippets` | Gone. `SnippetModel` and `PickerModel` use `appWork()` |
| `reloadNote` | `documentChanged` with the same `documentLoad()`. It says that the path or the file changed: the view reads again and keeps its place |
| `noteSaved` | `documentSaved(repository)`, after a task that wrote a file |
| none | `notified(message)`, for a message that is not an error |
| none | `work()` and `appWork()`, below |
| none | `leaveDocument()`: emits `aboutToChangeDocument`, for a close of the window |

```cpp
// What a task of a format uses on the worker thread.
struct DocumentWork {
  FileStore &files;
  const RepositoryConfig &config;
  const Repository &repository;
  // Null when the repository of the task is not the open one.
  DocumentIndex *index = nullptr;
  LocalState *state = nullptr;
  // The task puts the path of each file that it wrote here.
  QStringList written;
};

// Runs `task` on the worker thread, after the work before it. The error is the
// one of the repository, when it does not open.
template <typename Result>
QFuture<std::expected<Result, QString>>
work(QUuid repository,
     std::function<std::expected<Result, QString>(DocumentWork &)> task);

// The same with the data folder of the app, for data of no repository.
template <typename Result>
QFuture<std::expected<Result, QString>>
appWork(std::function<std::expected<Result, QString>(const AppPaths &)> task);
```

- After a task with a `written` path, the worker updates the index for each one. Then `Workspace` emits
  `documentSaved` and `documentsChanged`. Without it, the sync after a save stops, and no test of version 1
  sees that.
- `work()` is the only way to the files of a repository for a format. A format has no thread pool
  for files and no `FileStore` of its own.
- An open reads the index row first: title and format. Then `documentChanged` comes. The format
  reads the content with `work()`. A document with no index row, such as an excluded one, takes its
  file name as title.
- So there is a time between `documentChanged` and the end of the read. In that time the editor still
  shows the old text under the new path. The session and the saver keep their old path and their old load
  until the read ends, and the editor takes no input. A view ignores a document of another format, after
  its last save.
- `setBinExpiryDays` gets its own signal. Today each step of its `SpinBox` emits `repositoryChanged`,
  which loads the sidebar again (known from version 1).
- `foldersOn` skips links to folders, as the scan does (known from version 1).

### `DocumentSaver`

A type of the base. It holds what each editable format needs, taken out of `EditorController`:

- the states clean, changed, saving, conflict and error
- the timer of the automatic save, from `AppConfiguration`
- the conflict copy, and the redirect of later saves to that copy
- the number of the load, so that a result of an older document changes nothing
- a `SaveChain`: the stamp of the last write, and the older stamps of this load. It is one object for each
  load, in a `shared_ptr`. Only the tasks of `work()` touch it, on the worker thread

The owner gives it two functions, and tells it about each change. One returns the bytes to save. The other one
ends an input that is open, such as a cell of a table in phase 15. The saver calls it before each save, except the
one of its timer. A note gives none. It
saves in `aboutToChangeDocument`, when the application is not active, and on request. It saves one more
time in `documentChanged` with a new load, for the text that the user typed between the two signals.

- A save calls `work()` at once. It never waits for a save on its way: the next work of `Workspace`, such as a
  rename or a commit, is already behind it in the queue. The `SaveChain` gives the second save the stamp
  that the first one wrote.
- The continuation of a save has `Workspace` as its context, and a `QPointer` to the saver. If the view is
  gone, the message about a conflict copy goes to `Workspace::notified`, and an error to
  `Workspace::failed`.

`EditorController` keeps what belongs to a text: the document, the cursor, the lock, the triggers,
and the check of unsaved text after a load.

### `NoteSession`

The open note, in the Markdown module. `NoteView.qml` declares it. It has what `NoteContent` has
today: text, `TextFile`, metadata, link resolver, images, open count and editor state. It has
`toggleTask(line)`, which uses the `SaveChain` for the older stamps, as `toggleOn()` does. It emits
`noteChanged` after its read ends. `EditorController`, `NoteDocumentModel`, `LinkRouter`,
`OutlineModel` and `NoteInformation` take the session in place of `Workspace`.

The editor state of a note goes into a table of `LocalState` that each format can use:
`document_state (path TEXT PRIMARY KEY, state TEXT NOT NULL)`, with a JSON object of the format.
`LocalState::move()` moves its rows. Drop the table `editors`. The cursor positions of version 1 are
lost one time.

### `FormatViews`

```cpp
// A tab of the right panel.
struct FormatPanel {
  QString title;
  QUrl source; // A DocumentPanel
};

// What the shell shows for a format.
struct FormatView {
  QString formatId;
  QUrl icon;
  QUrl view;                      // A DocumentView
  QList<FormatPanel> panels;
  QUrl configuration;             // A section of the configuration page, or empty
  QString newLabel;               // "New note", or empty: no entry in the menu
};
```

- `FormatViews` is a QML type that nothing creates in QML. `Main.qml` gets it as the required
  property `formats`, next to `workspace`.
- `viewOf(formatId)` gives an empty `view` for a format with no view. The shell then opens the file
  with the app of the system, as for other files.
- The URLs have the form `qrc:/qt/qml/QtZettel/Markdown/NoteView.qml`.

### The QML contract

```qml
// DocumentView.qml, in QtZettel.Base
FocusScope {
    final required property Workspace workspace
    final required property AppConfiguration configuration
    // The text next to the title, such as "Saved".
    final property string status
    // The shell writes the place to show: a line, a page. The view goes there,
    // then sets -1 again.
    final property int place: -1
    // EDIT-14: the view takes the whole window.
    final property bool coversWindow: false
    final property list<DocumentAction> actions
    // Rows for the information dialog, under the ones of the file.
    final property Component information: null

    signal failed(message: string)
    signal notified(message: string)
    signal folderShown
}
```

```qml
// DocumentPanel.qml, in QtZettel.Base
Item {
    final required property Workspace workspace
    final required property DocumentView view

    signal placeRequested(place: int)
    signal navigated
    signal failed(message: string)
}
```

- `DocumentAction` is an `Action` with `final property bool staysOnBar: false`. Under 600 px, the
  bar moves the other actions into its menu.
- Each property of the contract is `final`. Without it, qmllint reports "can be shadowed" in each
  file that reads the property (measured on 2026-12-16).
- The shell writes properties and handles signals. It calls no method of a view.
- A panel casts `view` to the type of its own module, such as `view as NoteView`.

### `DocumentPane.qml`

- It has the bar: back, title, status, actions, information, right panel and menu. It keeps the
  object names of `NotePane`: `noteTitle` becomes `documentTitle`, and `notePane` becomes
  `documentPane`. Edit and find are actions of `NoteView`.
- A `Loader` holds the view. If the format of the next document is the same, the view stays.
- If the format changes, the pane changes the `Loader` with `Qt.callLater`. The view that goes away
  then gets `documentChanged` first, and saves the text that the user typed after
  `aboutToChangeDocument`.
- It loads with `setSource(url, {workspace, configuration})`, from a function that calls the method
  on the `id` of the `Loader`.
- If the load fails, the pane shows the name of the file and "Show in Finder", and reports the
  error.

### Right panel and information

- `RightPanel.qml` keeps its frame and its place in both width classes. A `Repeater` makes the tabs
  from `panels`. A format with no panel hides the button and the column.
- Markdown gives Outline, Backlinks and Tags, in this order. `BacklinksPanel` is in the base, because
  each format uses it.
- `DocumentInfoDialog.qml` shows name, folder, size, times and the open count. Under them it loads
  `information` of the view. Markdown gives words, characters, reading time and note ID.

### Configuration

- `AppConfiguration` goes to the base with all its keys, the ones of Markdown too. It keeps its values in
  members, so two objects on one INI file do not see the changes of each other. One object for the app is
  the simplest form.
- `ConfigurationPage.qml` loads the section of each format by its URL, after its own sections. The
  sections "Viewer" and "Editor" become the one of Markdown. The object names of the switches do not
  change.
- `SnippetsPage` opens from the Markdown section. The section has a signal `pageRequested(url)`,
  and the shell pushes that page. Each page that a format opens has the property `workspace` and
  the signals `closeRequested` and `failed`.

### Build

- `qtzettel_add_format()` gets its QML part: the module, the icons and the plugin. Each module has
  its own icons, because QML resolves `"icons/x.svg"` in the module of its file.
- The test `qmllint` becomes one test for each module: `qmllint:base`, `qmllint:shell` and
  `qmllint:<format>`. Do not use `all_qmllint`, which also takes the submodules.
- The resource map of `qmlpreview` joins the `_qt_generated_qrc_files` of each module. Its check
  looks under `src/`.
- Turn on the rule of `qtzettel_add_format()` that stops the configure if `qtzettel_core` links
  `md4c` or a format.
- `CLAUDE.md`: the section "Layout" gets the new folders. `README.md` gets a section "Add a format".

## Steps

### Step 37: Markdown without QML

Move the files of the row "Markdown, with no QML" to `src/formats/markdown/`, with the changes of the
CMake lists and nothing else in that commit. No core file includes a Markdown header after it.
`Workspace` still uses them: `qtzettel_ui` links `qtzettel_markdown` until step 39.

These test programs link `qtzettel_markdown` from this step: the ones of the types that moved, each one that
includes `noteformats.h`, and `tst_linkresolver`, if it still reads headings with the parser.

No new test. The tests move with their types, and the configure is the guard: it stops if the core
links `md4c`.

### Step 38: `Workspace` without the note

This step is hard: it changes the order of the saves of the user. Do the renames of D26 first, in
commits of their own. Build `work()`, then `DocumentSaver`, then `NoteSession`, each in its commit,
with the gate green. The new types start in `qtzettel_ui`, because the base and the QML module of Markdown
do not exist yet. Step 39 moves them. `OpenNote` reads the session in this step.

Tests of version 1 that guard this step. Each of them must pass:

- `tst_editorcontroller`: `switchOfRepositoryKeepsUnsavedText`, `autoSaveOffSavesOnLeaveOnly`,
  `openWithoutAChangeWritesNothing`, `textTypedDuringAConflictingSaveIsSaved`,
  `textTypedDuringASwitchOfRepositoryStaysInItsRepository`,
  `conflictCopyOfALeftNoteShowsAMessage`, `saveAfterASyncChangeMakesAConflictCopy`,
  `cleanEditorLoadsAnOutsideChange`
- `tst_viewer`: the tests of the task tap, such as `twoQuickTapsMakeNoConflictCopy`
- `tst_app`: `textTypedBeforeACloseIsSaved`
- `tst_syncservice`: `changedEditorIsSavedBeforeTheCommit`
- `tst_workspace`: `quitDuringWorkClosesTheConnectionsOnTheWorker`,
  `closeDuringAReadKeepsTheNoteClosed`, `refreshClosesANoteThatWentAway`

New tests, written before the change and green on the code of version 1:

| Test | Bug that it catches |
|---|---|
| `textTypedBeforeARenameGoesToTheNewName` (`tst_editorcontroller`) | A save runs after the rename: it finds no file at the old path, and writes a conflict copy in a folder that it makes again. No test of version 1 covers it |
| `textTypedBeforeAMoveGoesWithTheNote` | The same for a move to another folder |
| `saveStartsTheSync` (`tst_syncservice`) | With "Sync after a save" on, a save starts no sync, because nobody emits the signal. No test of version 1 covers it |

New tests of this step:

| Test | Bug that it catches |
|---|---|
| `keyTypedDuringTheReadStaysOutOfTheNewNote` (`tst_editorcontroller`) | The text of note A goes into the file of note B, because the path changed before the text |
| `conflictMessageShowsAfterTheViewIsGone` (`tst_app`, in step 39) | The user leaves a note for a file of another format. The save makes a conflict copy, and nobody says so |
| `expiryStepsKeepTheSidebar` (`tst_workspace`) | Each step of the expiry loads the sidebar again |
| `folderLinkIsNoDestination` (`tst_workspace`) | A link `loop -> .` fills the list of destinations until `ELOOP` |

### Step 39: modules and shell

Move the QML files and the types of the tables above. Build `FormatViews`, `DocumentView`,
`DocumentPanel`, `DocumentAction` and `DocumentPane`.

Tests in `tests/tst_documentpane.cpp`. The test registers a format `fake` with a QML module of its
own in `tests/fakeformat/`, with one text field that saves through `DocumentSaver`.

| Test | Bug that it catches |
|---|---|
| `formatShowsOnlyItsOwnActions` | The bar shows "Edit mode", or the panel shows "Outline", on a file that has neither |
| `textTypedBeforeASwitchOfFormatIsSaved` | The saver does not save at `documentChanged`, and the text that the user typed just before a switch of format is gone |
| `formatWithNoViewOpensInTheSystemApp` | A format with no view shows an empty pane |
| `viewThatFailsToLoadShowsTheFile` | A view with an error leaves the view of the document before it, with the new title |
| `secondTapOnAHeadingScrollsAgain` (`tst_app`) | The view keeps `place`, so the same value gives no change |

Then make one build with each option `QTZETTEL_FORMAT_*` off. This phase has no such option yet, so
test the function with the fake format.

## Known issues that this phase fixes

They are in files that move. Each is a commit of its own in step 39.

- `ViewerLink::kind` is a `QString` with six fixed names. Make it an `enum class`.
- `ownTextOf` in `richtextwriter.cpp` has a `default:` over `InlineType`. List the cases.
- `plainTextOf` exists two times, in `richtextwriter.cpp` and in `notemetadata.cpp`. Keep one.
- The marker label of `TextBlock.qml` sets no `textFormat`. Set `Text.PlainText`.
- `RepositoryEditor::TitleSource` copies the enum of the core. Use `QML_FOREIGN_NAMESPACE` or
  `Q_ENUM_NS` for the one of the core.

## Traps

- AUTOMOC finds `Q_OBJECT` only at the start of a line.
- A C++ type for QML must not take the name of a type of `QtQuick`, such as `Grid` or `Image`. The
  error is "Cannot assign to non-existent property".
- A view that the `Loader` destroys takes its C++ children with it. A continuation with a child as
  its context never runs.
- `Connections` to a property that can be null needs `ignoreUnknownSignals: false` and a check of
  null. Use the pattern of `Main.qml`.
- `tst_screens` opens the tabs of the right panel by index: 0, 1 and 2. Keep the order.
- No QML file can call `workspace.leaveDocument()`: the object is a property. `Main.qml` declares an
  `OpenDocument` with an `id`, and calls `leave()` of it in `onClosing`.
- `Main.qml` reads `focusMode` in three places. Each becomes `coversWindow` of the view, or false
  with no view.
- On Android, each program links the Qt modules that it needs itself. `qtzettel_formats` links them
  publicly, so that `QtZettel` and the test programs get them.
- The target of the shell keeps the name `qtzettel_ui` and the URI `QtZettel`. The tests load
  `QtZettel/Main`.

## Out of scope

- Any new format. The fake format of the test stays in `tests/`.
- The files of other formats in the lists. Phase 14.
- Changes to the sync.
- A failed save of a note that the user left. It shows an error and the text is gone, as in version 1. It
  stays in the notes for later.

## Report back

- The final form of `DocumentWork`, `work()`, `DocumentSaver`, `FormatView`, `DocumentView`,
  `DocumentPanel` and `DocumentAction`.
- How a format registers itself, as a list of steps. Phases 14, 15 and 16 follow it.
- The object names that changed.
- The build time of the gate before and after, and the number of objects that a change of
  `markdowndocument.h` compiles again. It was 90 of 271.
- Each test that needed more than a new name, an include, a constructor argument or a library.
