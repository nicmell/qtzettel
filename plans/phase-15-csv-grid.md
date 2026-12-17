# Phase 15: CSV grid

## Goal

After this phase, a CSV file opens in the app as a table that the user can edit. The table saves by
itself. A format bar shows how the app reads the file, and the user can correct it. These are steps
46 to 48 of version 2.

## Before you start

- Phase 14 is merged. The branch `phase-15-csv-grid` starts from `main`, in the lane `lane-b`.
- Phase 16 can run at the same time in the main checkout. It works in `src/formats/pdf/`. Both phases touch
  `CMakeLists.txt`, `src/app/CMakeLists.txt`, `src/app/formats.cpp`, `tests/CMakeLists.txt`, `tst_screens.cpp`,
  `bench_core.cpp`, `README.md`, `CLAUDE.md` and `TODO.md`. Keep both sides in the merge.
- The contract is `plans/csv/csv-in-qtzettel.md`. It owns the rules, the messages and the criteria.
- Decisions that apply: D30, D31 and D35.
- Mockups: the drawings "CSV", "Telefono" and "Dialoghi e stati" of the version 2 plan. In words:
  - Wide: the bar of the document has the title, "Saved", undo, redo and the menu. Under it is the
    grid, with the column titles on top and the row numbers on the left. Numbers align to the right.
    The current cell has a border in the main color.
  - The format bar is at the bottom of the pane: encoding, separator, quotes, decimal sign and the
    switch "Header". At its right end are the counts, "5 columns, 214 rows".
  - Under 600 px, one button at the bottom shows the format in short, such as "; · UTF-8 · Header". It
    opens a sheet with the five controls.
  - An error shows a banner over the grid, with the message and the button "Change format".
- Phase 12 gives `DocumentView`, `DocumentAction` and `DocumentSaver`. Phase 13 gives `CsvTable`,
  `CsvTableModel`, `CsvDetector` and `CsvDocumentFormat`. Phase 14 gives the menu "New" and the lists.

### Surface of phase 14

Read from the code of phase 14 before its merge.

- `src/app/CMakeLists.txt` has a loop over the formats that a build can leave out: `foreach(format IN ITEMS csv
  image)`. For each target that exists, it links the library and its QML plugin, defines
  `QTZETTEL_FORMAT_<NAME>` for `formats.cpp`, and adds the QML module to the resource map. `csv` is in the list
  already. `src/app/formats.cpp` registers `CsvDocumentFormat` in its block `#ifdef QTZETTEL_FORMAT_CSV`, with no
  view: add `views.add(csvView())` there.
- `tests/CMakeLists.txt` has a block `if(TARGET qtzettel_csv)`. It defines `QTZETTEL_FORMAT_CSV` for
  `tst_gitrepository`, `tst_searchcontroller` and `tst_app`. A test of a format in a shared test program has the
  same guard, as `linkToATableOpensIt` and `searchFindsACellOfATable` have. `tst_screens` gets the define in the
  same block, as `QTZETTEL_FORMAT_IMAGE` does for the screens of an image.
- The menu "New" lists `FormatViews::newDocuments`: the formats with a `newLabel`, each with the icon of its
  view. `NewDocumentDialog` asks for the title. `NoteListModel::newDocumentFileName(formatId, title)` shows the
  name, and `createDocument(formatId, title)` calls `newFile()` of the format.
- `Workspace::open()` sends a file of a format with no view to `Workspace::openOutside(path)`: the app of the
  system, with no open in the app. With `csvView()` added, a CSV file opens in the pane.
- `Workspace::documentsChanged(paths)` gives the changed paths, or an empty list for "all". The lists keep their
  rows through `WorkspaceModel::updateRows()`.
- The `[[` picker writes a link to a document that is not a note with its extension: `[[data.csv]]`.
- `DocumentAction.showsText` shows the text of an action on the bar in place of its icon.
- The rows of the list take their icon from `FormatViews::iconOf(formatId)`, and the role `formatIcon`.
- The preview of a CSV file says "1 rows" for one row (`csvdocumentformat.cpp`). Step 46 fixes it.

## Requirements

The sections "Format that the user sets", "Commands", "Save", "Convert" and "New table" of the
contract, the criteria C13, C22, C23, C26 to C34, and these:

| ID | Requirement |
|---|---|
| GRID-01 | The grid shows only the cells in view. A file of 100,000 rows with 12 columns opens in less than 1 s |
| GRID-02 | The titles and the row numbers stay in view during a scroll |
| GRID-03 | The user can change the width of a column. The width stays until the file closes |
| GRID-04 | Enter, F2 or a double click opens the cell with its value. A typed character opens it with that character as its text. Enter keeps the text and goes down. Tab keeps the text and goes right. Escape drops the text |
| GRID-05 | A click on a row number or a title selects the row or the column. Shift makes a range. Command, or Control on other systems, adds one |
| GRID-06 | On a touch screen, a tap makes a cell current, a second tap opens it, and a long-press opens the menu. A tap on a row number or a title selects that one row or column |
| GRID-07 | Each command is in the menu of the document, in the menu of its row or column, and has a key if the platform has a standard one |
| GRID-08 | If a cell cuts its text, a tooltip shows all of it under the pointer |

## Design

`qtzettel_add_format(csv ...)` gets its `QML_URI QtZettel.Csv`.

| Type | Role |
|---|---|
| `CsvSession` | A QML type. The open table: load, save, format, model and commands |
| `CsvView.qml` | The `DocumentView` |
| `CsvGrid.qml` | The `TableView` with its headers and its selection |
| `CsvCellEditor.qml` | The editor of one cell |
| `CsvFormatControls.qml` | The five controls, for the bar and for the sheet |
| `CsvConvertDialog.qml` | "Convert…" |

### The table under the grid

The reviews of phase 13 left four points in `CsvTable` and `CsvTableModel`. The grid needs them, so step 46 starts
with them.

- Memory. `CsvTable` keeps the text of all edits in one string, `m_edits`, that only grows, and each entry of the
  history points into it. 20 column commands on 100,000 rows of 12 columns hold about 400 MB of text and 48 MB of
  inverses (estimate of the review). A cap on the history alone frees nothing. So each command gets a text of its
  own, and a record of a command shares that text, as a `QString` does. A text goes away with the last record that
  uses it. The history of `CsvTableModel` keeps at most 100 entries, and at most 64 MiB of the text that their
  commands made. The oldest entries go first. The newest entry always stays, so the last command can be undone.
- The cost of a command. `updateColumnCount()` walks all records after each change (`csvtable.cpp:627`), and a
  command of the model makes three such walks. A clear of a column of 100,000 rows is 100,000 changes of one cell,
  so it walks 3 × 10^10 records (estimate). Keep the number of records for each field count, and change it only
  for the records of a change. `moveRows` copies the whole list of records (`csvtable.cpp:541`): copy only the
  records between the two places. `insertRows` and `insertColumns` take a count with no bound: a command that
  would pass 1,048,576 rows or 16,384 columns is refused, with a message.
- The model and QML. `canUndo()` and `canRedo()` have no signal, so a button of the bar cannot follow them. They
  become properties with a NOTIFY signal, which a command, an undo, a redo, a read and the cap of the history emit.
  `CsvSelection` is not a `Q_GADGET`, so QML cannot read the selection that a command gives. QML does not need it:
  the session makes the `CsvSelection` from the `ItemSelectionModel` of the grid, and writes the selection that
  the command gives back into it. A clear of a column gives one `dataChanged` for each cell, over the whole row
  of the cell. The model also makes each change twice: the table makes it, then the model undoes it and makes it
  again between the signals of Qt (`take()`, `csvtablemodel.cpp:413`). Make each change once: the table checks a
  command and gives its change, and the model makes it between the signals. A clear is one change, with one
  `dataChanged` over its rows and columns.
- Measures. Phase 13 measured in Debug: a read of 100,000 rows of 12 columns through the model in 407 ms and
  90 MB, an added column in 474 ms, and `bytes()` in 99 ms. Step 48 measures them again in Release. The targets
  are in step 48.

### `CsvSession`

Properties: `workspace`, `configuration`, `model` (the `CsvTableModel`), `format` in its five parts,
`readOnly`, `error`, `status`, `typed` (the text of the open cell), `canUndo`, `canRedo`.

- It loads with `Workspace::work()`: read the bytes, take the kept format or run the detection, read
  the table. The table goes to the main thread with one move. No copy.
- It saves with `DocumentSaver`. The bytes come from `CsvTable::bytes()` on the main thread.
- If the time of `bytes()` for 100,000 rows is over 16 ms, build the bytes on the worker from a copy of
  the records. `QString` shares its text, so that copy is cheap.

The open cell:

- The editor writes each change of its text into `typed`, and the session keeps the cell of `typed`.
- These put `typed` into the model first: another cell that opens, a change of the current cell, a command, a
  change of format, and each save that is not the one of the timer. `DocumentSaver` has a function for that:
  the save runs in its handler of `aboutToChangeDocument`, which can come before the one of the session.
- The save of the timer leaves `typed` alone. Else Escape cannot drop the text, and the undo gets steps in the
  middle of a word. If the application goes to the background, the save takes `typed`: Android can stop the
  app there.
- Escape clears `typed` first.
- If the table refuses the value, the cell stays open with its text, the border gets the error color,
  and the message shows under the cell. At a leave, the cell keeps its old value, and the message goes
  to `notified`.

The kept format:

- `document_state` of `LocalState` holds it as JSON, for a path. The session writes it only after the
  user changed the format.
- If the file gives an error with the kept format, the session runs the detection and drops the kept
  format.

A change of format:

1. Put `typed` into the model. Save, and wait for the result. From here to the end of the read, the grid is
   read-only.
2. If the save made a conflict copy or failed, stop and show it. The format does not change.
3. Read the file again with the new format. The undo history ends.
4. Keep the current row and column, if they still exist.

An outside change, for example from a sync:

- An open cell whose text is not the one of the model is an unsaved edit. Else the rows move under it, and its
  text goes into another record.
- With no unsaved edit, the session reads the file again and keeps the current cell.
- With an unsaved edit, the next save makes a conflict copy, as for a note.

### `CsvGrid`

- `TableView` with `HorizontalHeaderView` and `VerticalHeaderView` of QtUiLib, and `ItemSelectionModel`.
  `reuseItems` stays on. No `SelectionRectangle`: no command works on a block of cells, and its drag fights with
  the scroll of a finger.
- The delegate is `TableViewDelegate` of QtUiLib with our own `contentItem` and our own
  `TableView.editDelegate`. The edit delegate of QtUiLib calls `console.warn` if the model refuses a value,
  and it drops the text if the focus goes away.
- The labels of the three delegates of QtUiLib set no `textFormat`, so a value with markup shows as rich text.
  Give the cell, the title and the row number a `contentItem` of our own with `Text.PlainText`.
- `editTriggers` is `TableView.NoEditTriggers`. The grid opens the editor itself with `edit(index)`, from its
  keys and its taps. The trigger for any key also takes the Delete key, and the edit key is Enter but not F2.
- A column starts with the width of the widest value of its first 200 rows, from 60 to 320 px. Measure
  with `QFontMetricsF`, in `CsvSession`.
- A value shows on one line. A line break shows as a space with a mark in the secondary color. The
  editor of a value with a line break is a `TextArea` in a dialog, because the cell has one line.
- The row numbers count the rows under the header from 1. The message of an error counts the records of
  the file: show both in the message if they differ.
- The grid never resets its model for an edit.

### Format bar

- Each change goes to the session at once. While the file loads again, the bar is not active.
- The encodings show names that a user knows: "UTF-8", "UTF-16", "UTF-32", "Western (Windows 1252)" and
  "Western (ISO 8859-1)". LE and BE show only if the file has that order.
- The quote style shows as "Quotes: "" ", "Quotes: \" " and "No quotes".
- A state with an error keeps the bar active. This is the only way out of the error.

### Commands

The section "Editing and writing" of the contract has the commands, what they work on, and when they are not
active.

| Command | Key |
|---|---|
| Add row above, add row below, add column left, add column right | none |
| Move row up, move row down | Alt+Up, Alt+Down |
| Move column left, move column right | Alt+Left, Alt+Right |
| Delete rows, delete columns | none |
| Clear | Delete, and Backspace on macOS |
| Rename column | Enter on a title |
| Copy, cut, paste, undo, redo, select all | The standard keys |
| Convert… | none |

### New table and facts

- `CsvDocumentFormat::newFile()` gives the name and `,,` with LF. `FormatView::newLabel` is
  "New table".
- The icon is `table`. The panels are `BacklinksPanel` only. The information rows are the counts and
  the format.

## Steps

### Step 46: grid and save

The step has two commits. The first one changes the table and the model, as "The table under the grid" says,
with these tests in `tests/tst_csvtable.cpp` and `tests/tst_csvtablemodel.cpp`. It does not tick the step.

| Test | Bug that it catches |
|---|---|
| `historyKeepsTheLast100Steps` | 1,000 edits keep 1,000 entries in the history, and the memory grows with each one |
| `largeCommandsDropTheOldestSteps` | Column commands on a table of long rows keep all their text after it passes 64 MiB. The test also undoes each step that stays, and each undo gives back the bytes from before its command |
| `clearOfALongColumnIsQuick` | A clear of a column of 50,000 rows walks all records three times for each cell, and the window stops. The limit is 10 times the time of the fixed code in the gate. Write both times in the report |
| `clearOfAColumnSignalsOnce` | A clear of a column of 1,000 rows gives 1,000 `dataChanged`, each over a whole row |
| `commandPastTheLimitsIsRefused` | `insertRows` with a count of 2^31, or a paste of 1,048,577 lines, runs out of memory and ends the app |
| `undoFollowsTheHistory` | The button Undo stays off after an edit, or stays on after a change of format ends the history |

The second commit builds the grid and the save, with the tests below in `tests/tst_csvsession.cpp` and
`tests/tst_csvview.cpp`. It ticks the step.

The loop of `src/app/CMakeLists.txt` adds the QML module of `qtzettel_csv` to the resource map as soon as
`qtzettel_add_format(csv …)` has its `QML_URI`. The test `qmlpreview-maps-app-qml` looks for each QML file under
`src/`, and fails without it.

`linkToATableOpensIt` of phase 14 expects that a tap opens the file in another app. With the view of this step, it
expects the table in the pane.

| Test | Bug that it catches |
|---|---|
| `newTableOpensWithThreeColumns` (C34) | The detection reads `,,` as one column |
| `openCellIsSavedAtASwitchOfDocument` | The user types in a cell and taps another note: the editor closes and the text is gone |
| `anotherCellKeepsTheText` | The user types in a cell, taps another cell and types there: the first text is gone |
| `timedSaveLeavesTheOpenCell` | The save of the timer takes half of a word, and Escape does not drop it |
| `openCellKeepsItsRecordAfterASync` | A sync adds a row above, and the text goes into the wrong row |
| `openCellIsSavedBeforeASync` | The commit of the sync has the old value |
| `openWithNoEditWritesNothing` | The app changes a file that the user only looked at |
| `syncWithAnUnsavedEditMakesACopy` | The save covers the version of the other device |
| `syncWithNoEditKeepsTheCurrentCell` | The grid jumps to the first cell at each sync |
| `escapeDropsTheText` | Escape closes the editor, and the next save writes the text |
| `refusedValueStaysInItsCell` (C22) | The text is gone, and the user does not see why |
| `headerOnRenamesTheColumn` | The new title goes into the first row under the header |
| `fileOver50MiBSaysSo` | The app reads a file of 400 MB into memory |
| `valueWithMarkupShowsAsText` | `<b>x</b>` in a cell shows in bold |
| `previewOfOneRowSaysRow` (`tst_csvdocumentformat`) | The list says "1 rows" |

### Step 47: format bar and errors

This step is hard: a wrong state here saves a file that the app read in a wrong way.

| Test | Bug that it catches |
|---|---|
| `changeOfSeparatorKeepsTheEdit` (C32) | The edit is lost, or goes into the file with the new separator |
| `changeOfFormatWritesNothing` | The change of a separator writes the file in the new format |
| `fileWithAnErrorIsReadOnly` (C13) | An edit saves the rows before the error, and the rest of the file is gone. The test tries each command |
| `errorLeavesTheBarActive` | The user cannot leave the error |
| `keptFormatOpensAgain` | The app detects the format again, and the correction is lost |
| `keptFormatGoesWithARename` | The format belongs to the old path |
| `keptFormatWithAnErrorIsDropped` | Another app writes the file again with `,`, and it opens with an error each time |
| `failedSaveKeepsTheFormat` | The save fails, the file loads again, and the edit is gone |

### Step 48: commands

| Test | Bug that it catches |
|---|---|
| `movedColumnIsInTheFile` | The view moves the column, and the file keeps the old order |
| `commandTakesTheOpenCell` | "Delete row" with an open cell writes the typed text into the next row |
| `copyGivesTabsAndRows` (C29) | Another app pastes the block into one cell |
| `refusedTextStopsTheCommand` | The open cell has a text that the table refuses. "Delete row" runs, and the text is gone |
| `pasteOfOneValueReplacesTheCell` | One copied word makes a new row |
| `addedRowIsSelectedInTheGrid` (C26) | The command gives a selection that QML cannot read, and the grid selects nothing |
| `deletedRowsComeBackSelected` (C31) | The undo works, but the user does not see where |
| `convertLeavesTheFileAlone` (C33) | "Convert…" changes the open file |
| `convertNamesTheCellThatDoesNotFit` (C23) | The copy has `?` in place of a character |
| `convertRefusesANameInUse` | The copy replaces another file |
| `commandsAreInTheMenuAt360` | The bar hides a command that no menu has |

Add to `tst_screens`: the grid, an open cell, the grid with an error, the format sheet, "Convert…"
and a file over the limit.

Then measure with `bench_core csv`: open, first scroll to the end, one edit with its save, for 100,000
rows with 12 columns. The target of the open is 1 s, from the tap to the first frame with cells.

Measure these too, in Release, on the same file. They replace the measures in Debug of phase 13.

| Measure | Target |
|---|---|
| The read through the model | Part of the 1 s of the open |
| One edit of a cell, in the model | 1 ms |
| One move of a row | 1 ms |
| An added column | 100 ms |
| `bytes()` | 16 ms, else the bytes come from the worker, as `CsvSession` says |
| The memory of the process with the table open, over the memory before the open | 100 MB |
| The same after 20 added columns | 200 MB |

Run the measures only while the other lane does not compile: else the numbers are wrong.

## Traps

- Qt closes the editor of a cell at a loss of focus and does not commit it. `typed` is the answer. Do
  not count on `TableView.onCommit`.
- `TableView.editDelegate` is a child of the cell. The reuse of delegates can destroy it during a
  scroll. The session must not hold a pointer to it.
- `forceLayout()` is necessary after a change of a column width.
- A `C++` type with the name `Grid`, `Table` or `Cell` is a risk: `Grid` is a type of QtQuick.
- `HorizontalHeaderView` takes its titles from `headerData` with the role of `textRole`.
- qmllint reports a call through `grid.model`. Call the methods of the session by its id.
- The row height of QtUiLib is 40 px, and 56 px with the touch size (from the code, not measured).
- A `TapHandler` for the right button sets `acceptedDevices`, as `CLAUDE.md` says.

## Out of scope

Sort, filter, find in the table, formulas, a drag of rows or columns, types for columns, and widths
that stay after a close.

## Report back

- The three measures of `bench_core csv`, and the table of the measures of the table with their targets.
- The two times of `clearOfALongColumnIsQuick`.
- The object names of the new screens, and the keys of the commands.
- Where the contract of phase 12 did not fit, and what changed.
- Each criterion of the contract with its test, as a table.
