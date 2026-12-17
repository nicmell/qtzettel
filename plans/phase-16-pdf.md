# Phase 16: PDF

## Goal

After this phase, PDF files open in the app: continuous pages, zoom, rotation, selection, links, find,
outline and thumbnails. The search of a repository finds the text of its PDF files. These are steps
49 to 52 of version 2.

## Before you start

- Phase 14 is merged. The branch `phase-16-pdf` starts from `main`, in the main checkout.
- Phase 15 can run at the same time in the lane `lane-b`. It works in `src/formats/csv/`. Both phases touch
  `CMakeLists.txt`, `src/app/CMakeLists.txt`, `src/app/formats.cpp`, `tests/CMakeLists.txt`, `tst_screens.cpp`,
  `bench_core.cpp`, `README.md`, `CLAUDE.md` and `TODO.md`. Keep both sides in the merge.
- The repository `qpdf-reader` is under GPL-2.0-or-later. The owner of QtZettel is its one author, and allowed the
  use of its code in QtZettel on 2026-12-16.
- Decisions that apply: D36, D37 and D38.
- The repository `qpdf-reader` is next to this one, at commit d5ee43c. It is a reader of the owner, on
  Poppler. Read it for the behavior of the view. Do not link Poppler and do not copy its calls. The
  table "From qpdf-reader" says which file helps where.
- Qt PDF of Qt 6.12.0 is installed for macOS and for Android. The app does not link it yet.
- Mockup: the drawing "PDF" of the version 2 plan. In words: the pages are in one column on a neutral
  background. The bar has the page field, "12 / 48", zoom out, the scale, zoom in, find, and the menu.
  The menu has fit width, fit page, rotate and "Dark pages". The right panel has the tabs Outline,
  Pages and Backlinks.
- Phase 12 gives the contract. Phase 14 gives `openDocument(path, fragment)`, `documentFragment` and
  the lists.

### Surface of phase 14

Read from the code of phase 14 before its merge.

- `Workspace::openDocument(path, fragment)` opens a document with a fragment. The property `documentFragment`
  has the NOTIFY `documentFragmentChanged`. An open of the document that is open, with another fragment, emits
  `fragmentRequested` and no `documentChanged`. `LinkRouter` of Markdown calls `openDocument()`, and reads the
  fragment at each `documentChanged` and at each `fragmentRequested`: the PDF view does the same.
  `SearchController` opens a result with `setDocumentPath(path)`, which has no fragment: step 52 changes it to
  `openDocument()` with `search=<term>` for a PDF.
- A link resolves to a document of each format: `ResolvedLink::fragment` is the text after `#`, and
  `LinkableDocument` has `isNote`. A link with no extension names a note only.
- `src/app/CMakeLists.txt` has a loop over the formats that a build can leave out: `foreach(format IN ITEMS csv
  image)`. For each target that exists, it links the library and its QML plugin, defines
  `QTZETTEL_FORMAT_<NAME>` for `formats.cpp`, and adds the QML module to the resource map. Add `pdf` to the
  list, and a block `#ifdef QTZETTEL_FORMAT_PDF` to `src/app/formats.cpp`, as the block of the image format.
- `tests/CMakeLists.txt` has a block `if(TARGET qtzettel_image)` with the define of `tst_screens` and the
  program `tst_imageview`, and the test `app-apk-has-image-plugins` in an `if(TARGET qtzettel_image)` inside
  `if(ANDROID)`. The PDF tests take the same form.
- The image format is the model of a view with a zoom: `src/formats/image/ImageView.qml`. Its keys are
  `Shortcut` items with `enabled: view.visible`. `DocumentPane` holds one view at a time, so no other view gets
  them. `DocumentAction.showsText` puts the scale on the bar as text.
- `ImageFormat::merged()` gives the local bytes with `keepsTheirs`, also with no ancestor.
- An import writes its index row through `DocumentWork::written`, in `ImportController::place()`
  (`src/shell/importcontroller.cpp`), as a new file does. Step 52 starts the second pass from that index write.
- The schema of the index is still at version 4.

### Facts about Qt PDF

Measured on 2026-12-16 with Qt 6.12.0, on a PDF of 500 pages of text with 22,500 matches:

| Fact | Number |
|---|---|
| Open | 1.3 to 3 ms. It works on a worker thread, with its document made there |
| One page of 1547 × 2189 px | 4.4 ms |
| Text of one page, `getAllText()` | 1.7 to 2.5 ms |
| Find in the text of all 500 pages | 0.85 s |
| One rectangle with `getSelectionAtIndex()` | 1.6 ms |
| The same find with `QPdfSearchModel` | more than 50 s |
| A thread that draws with no pause, and another one that asks for a selection | it waits 5.1 s |
| The same with a pause of 1 ms between two pages | it waits 6.5 ms |

- Qt PDF has one lock for the process. The lock is not fair: the thread that just let it go takes it
  again.
- The index of a character in `getAllText(page).text()` is the index for `getSelectionAtIndex()`. The
  text has CR LF between lines, and both characters count.
- `render()` gives a transparent background. Pass white as the fill color.
- `setScaledClipRect()` draws a part of a page. 1024 × 768 px of a page at 4096 px took 3 ms.
- A broken file gives `Error::InvalidFileFormat`. A file with a password gives
  `Error::IncorrectPassword` with no password, with an empty one and with a wrong one.
- `load()` on an open document closes it first, and that forgets the password: the second load gives
  `IncorrectPassword`. `close()`, then `setPassword()`, then `load()` works.
- Points and rectangles are in the space of `render()` and `pagePointSize()`: from the top left, in points,
  after the rotation that the file gives the page. On a page with `/Rotate 90`, `boundingRectangle()` had a
  negative width. Call `normalized()`.

## Requirements

| ID | Requirement |
|---|---|
| PDF-01 | The pages are in one column. Only the pages near the view are in memory |
| PDF-02 | The window never waits for a page. A page that is not ready shows as a white sheet of its size |
| PDF-03 | Zoom: fit width, fit page, 25% to 500%, with wheel, pinch and keys. The point under the pointer stays |
| PDF-04 | Rotation in steps of 90°, for the view only. "Dark pages" inverts the colors of the pages |
| PDF-05 | The user selects text on one page and copies it. On a touch screen, a long-press selects a word |
| PDF-06 | A link to a page goes there. A link to the web asks first, and shows its address |
| PDF-07 | Find in the document marks each match, gives the count and goes to the next or the previous one |
| PDF-08 | The tab Outline shows the outline. The tab Pages shows a small image of each page |
| PDF-09 | The app opens a PDF at its last page and zoom |
| PDF-10 | A PDF with a password asks for it. The app keeps it in memory while the file is open, and writes it nowhere |
| PDF-11 | The search of the repository finds a word in a PDF. The text of PDF files arrives after the scan, and the app stays quick in that time |
| PDF-12 | `[x](file.pdf#page=12)` opens page 12 |
| PDF-13 | If a sync changes the open file, the view shows the new one at the same page |

Highlights and notes that are in the file show. The app writes none (D37).

## Design

The library is `qtzettel_pdf` in `src/formats/pdf/`, with the module `QtZettel.Pdf`. It links
`Qt6::Pdf`. It does not use `Qt6::PdfQuick`.

| Type | Role |
|---|---|
| `PdfEngine` | One thread for the process, with a queue. Each call to Qt PDF of the view runs there |
| `PdfFile` | A QML type. The open document: pages, state, password, outline |
| `PdfPageModel` | The pages: size, label, links and matches |
| `PageImageRequest` | One page image: page, size in pixels, part, dark |
| `PdfImageProvider` | A `QQuickAsyncImageProvider` for one `PdfFile` |
| `PdfSelection` | The selection on one page, and its text |
| `PdfFinder` | The find in the document |
| `PdfFormat` | The `DocumentFormat` with the ID `pdf` |
| `PdfView.qml`, `PdfPages.qml`, `PdfPage.qml` | The view, the column and one page |
| `PdfOutlinePanel.qml`, `PdfPagesPanel.qml` | The tabs |
| `PdfPasswordDialog.qml`, `PdfLinkDialog.qml` | The questions |

### `PdfEngine`

- There is one for the process. The first `PdfFile` makes it, and `qAddPostRoutine()` destroys it: after the
  QML engine and before the `QApplication` ends. A static object goes after the lock of Qt PDF, which is a
  static too, and the last `QPdfDocument` then uses a lock that is gone.
- It owns a `QThread`. The `QPdfDocument`, `QPdfBookmarkModel` and `QPdfLinkModel` of a file live on
  it, and go away on it.
- The queue has four classes, in this order: visible pages and selection, pages near the view, find,
  thumbnails. A task runs in one go and asks for one page at most.
- Between two tasks the thread sleeps for 1 ms, if the last task took the lock. So the index text of
  step 52, on another thread, gets the lock too.
- Each task has a cancel flag. A scroll cancels the images of the pages that left.
- The GUI thread calls no function of Qt PDF.

### `PdfFile`

- `url`, `pageCount`, `largestPage`, `state` (`Loading`, `Ready`, `NeedsPassword`, `Broken`,
  `Unsupported`), `pages`, `imageSource(page, part, dark)`, and the function `unlock(password)`.
- A file of at most 64 MiB is read into memory. A larger file stays open through `StorageKit::File`.
  Reason: the checkout of libgit2 can write into the file that exists (`O_TRUNC`, `checkout.c:1544`), so an
  open document can read two versions. For a file over 64 MiB that can still happen until the load after the
  sync: a known limit.
- The read of the bytes goes through `Workspace::work()`. A file over 64 MiB is the one exception: the engine
  opens it by its path.
- The sizes of the pages come on demand in blocks of 100, so that a file of 5,000 pages opens at once.
  Until then, a page has the size of the first page.
- The image provider has the name `pdf`, one for each QML engine. `PdfFile` is a `QQmlParserStatus`: in
  `componentComplete()` it adds the provider if the engine has none. Nobody removes it. In a constructor,
  `qmlEngine(this)` is null.
- The ID of an image has the number of its `PdfFile`, the revision, the page, the part and "dark". If that file is
  gone, the response gives an error. A response with a cancel must still emit `finished()`.
- It keeps the password in memory while the file is open. Each load is `close()`, `setPassword()`, `load()`.
- After `documentChanged` for the same path with a new stamp, it loads again and keeps page, zoom and
  rotation. The URL of an image has a revision number, so that no old image shows.

### The view

| From qpdf-reader | Use here |
|---|---|
| `PageView.qml`: `keepPoint`, `zoomAround`, `fitToSize`, `updateCurrentPage`, `jumpTo`, the `PinchHandler` | The logic as it is, with types, for `PdfPages.qml` |
| `PageDelegate.qml`: `detailRegion` and its timer | A page image has at most 4096 px on a side and 8 million pixels. Over that, a second image shows the visible part |
| `PageDelegate.qml`: the `MouseArea` for the selection | The same states. A drag selects with a mouse. On a touch screen a drag scrolls, and a long-press selects |
| `ViewState.qml` | `PdfViewState.qml`, with an `enum` for the zoom mode |
| `pageimagerequest.cpp` | The ID of an image and its limits |
| `pageimageprovider.cpp` | The response with its cancel flag |
| `DocumentState.qml`, `IconFont.qml`, `AppToolBar.qml`, the annotation files | Not used |

- Replace each `var` with a type. qmllint runs with all its categories.
- The colors come from `Theme.maps`. The page is white. The marks of the matches and of the selection
  are half transparent.
- Keys: Page Up, Page Down, Home, End, the arrows, the standard keys for find, find next, find previous,
  copy, zoom in and zoom out, `Ctrl+0` for fit width and `Ctrl+1` for 100%.
- `place` of `DocumentView` is the page from 0.

### Selection and links

- `QPdfDocument::getSelection(page, start, end)` gives the text and its outlines for two points. One
  request is in the queue at most: a newer one replaces it.
- A word: take the character at the point with `getSelection()` of a small rectangle, then extend it in
  the text with `QTextBoundaryFinder`.
- Links come from `QPdfLinkModel`, one page at a time, when the page comes into view.
- The link dialog opens `http`, `https` and `mailto` only. For another scheme it shows the address, with
  no button to open.

### Find

- `PdfFinder` takes the text of one page at a time, and looks for the term with
  `Qt::CaseInsensitive`. It keeps the place of each match as page, index and length.
- The rectangles come only for the pages in view, with `getSelectionAtIndex()`.
- It starts at the current page, so that the first match shows soon. The order of the matches is the
  order of the pages.
- It stops at 10,000 matches and says so. A change of the term cancels the run: each result has the
  number of its run.
- It does not use `QPdfSearchModel`. The table above has the reason.

### State of the document

`document_state` of `LocalState` holds page, offset on the page, zoom mode, scale, rotation and dark.
Write it 1 s after the last change, and in `aboutToChangeDocument`.

### Text in the search

```cpp
// In DocumentFormat. True: the scan stores the file with its name only, and
// asks for the facts later, on a thread of its own.
virtual bool readsFactsLater() const { return false; }
```

- `FactsSource` gets `const std::atomic_bool &cancelled`.
- `documents` gets the column `pending INTEGER NOT NULL DEFAULT 0`. The version of the schema goes to 5.
- After a scan, `Workspace` takes the pending documents one at a time. It reads the facts on the global
  thread pool, with one task at a time, and writes the row on the worker thread. So a save waits for
  one row at most, never for a PDF.
- The row gets the stamp that the file had before the read. If the file changed in that time, it stays
  pending.
- Each index write that leaves a pending row starts the pass, if it does not run: the scan, an import, a new
  file, and the files that a sync changed. Each of them sets `pending` for such a format.
- A switch of repository and the end of the app cancel the task, and the rest stays pending. A sync does not
  cancel it: with the sync after each save, the pass would never end. The stamp covers a file that the sync changed.
- `PdfFormat::readFacts()` uses its own `QPdfDocument` on that thread, with a pause of 1 ms after each
  page. Facts: the title of the metadata if it is not empty, else the file name. The preview is
  "48 pages". The text is the text of the pages, at most 4 MiB.
- `merged()` gives the local bytes with `keepsTheirs`, as for an image. `factsLimit()` is 256 MiB: a larger
  file gets its name only.
- The error of Qt PDF comes from a state of the process that Qt reads after it let the lock go. So a load in the
  second pass can take the error of a load in the engine. If a file is broken or locked in the pass, load it one more time
  before you write that.
- A PDF with a password gives its name and the preview "Locked". It does not stay pending.
- The sidebar shows "Reading 12 files…" while documents are pending.
- A result of the search shows its snippet, as for a note. It opens the document with the fragment
  `search=<term>`, and the view starts its find with it.

### Fragments

`page=<n>` goes to page n from 1. `search=<term>` starts the find. Another fragment has no effect.

## Steps

### Step 49: document and page images

This step is hard: threads, and one lock for the process.

Tests in `tests/tst_pdffile.cpp`. Make the files with `QPdfWriter`. `QPdfWriter` makes no outline, no
`/Rotate` and no password, so put small files in `tests/data/pdf/`, with a text file that says how each one was
made. A PDF with an outline, a link and `/Rotate` is 1 KB of text that a script writes. For the password,
`PDFDocument.write(to:withOptions:)` of PDFKit works from a Swift script on macOS, with `.userPasswordOption`.
Install no tool for this.

| Test | Bug that it catches |
|---|---|
| `windowStaysFreeDuringARender` | The GUI thread waits for the lock. During a task of 500 ms, the test uses each public function of `PdfFile`, the model, the selection and the find, and each one returns in less than 50 ms |
| `lockedFileLoadsAgainAfterASync` | The sync changes the open file, and the app asks for the password again |
| `scrollCancelsThePagesThatLeft` | A fast scroll to page 400 draws 400 pages first |
| `wrongPasswordAsksAgain` | The view is empty with no message |
| `brokenFileSaysSo` | The same for a file that is cut |
| `changedFileShowsAtTheSamePage` | The sync changes the file, and the view shows old pages, or goes to page 1 |
| `closeDuringALoadLeavesNothing` | The result arrives after its `PdfFile` is gone. ASan finds it |
| `largePageStaysUnderTheLimit` | A plan of 3 × 2 m at 500% asks for an image of 2 GB |

### Step 50: the view

Tests in `tests/tst_pdfview.cpp`.

Add `pdf` to the loop of the formats in `src/app/CMakeLists.txt`: the loop adds its QML module to the resource map.
The test `qmlpreview-maps-app-qml` looks for each QML file under `src/`, and fails without it.

| Test | Bug that it catches |
|---|---|
| `pinchKeepsThePointUnderTheFingers` | The page jumps away at a pinch |
| `rotationKeepsThePage` | After a rotation, another page shows |
| `fitWidthFollowsTheWindow` | The page stays small after a change of the width |
| `selectionCopiesItsText` | The copy has the text of the line, or none, at a zoom of 200% and after a rotation |
| `dragScrollsOnATouchScreen` | A finger selects text, and the user cannot scroll |
| `webLinkAsksFirst` | A PDF opens a web page with one tap |
| `darkPagesInvertTheImage` | The switch changes the background only |

### Step 51: find, panels and last position

| Test | Bug that it catches |
|---|---|
| `newTermDropsTheOldMatches` | Matches of the old word arrive after the new ones |
| `findNextGoesOverTheEnd` | The last match is a dead end |
| `outlineGoesToItsPlace` | The page is right, but the view shows its top |
| `thumbnailsDoNotStopThePages` | The tab Pages draws 500 images before the page in view |
| `fileOpensAtItsLastPage` | It opens at page 1 |
| `positionGoesWithARename` | The timer of 1 s writes the position after the rename, for the old path |

### Step 52: text in the search, and links to a page

This step is hard: it changes a stored format, and adds work at the start of the app. The first start after it
deletes the index and scans again, as phase 11 says for a new version. If the schema in `main` is not at version 4,
take the next number.

| Test | Bug that it catches |
|---|---|
| `listShowsBeforeTheTextOfThePdfs` (`tst_workspace`) | After a clone with 100 PDF files, the list stays empty for a minute |
| `saveDoesNotWaitForAPdf` | A save waits until the text of a book is read |
| `quitDuringTheSecondPassIsQuick` | The app closes after the last page of the book. The limit is 100 ms |
| `lockedPdfDoesNotStopTheOthers` | One password stops the pass, or it starts again at each scan |
| `syncDoesNotStopThePass` | With "Sync after a save" on, the text of the PDF files never arrives |
| `importedPdfIsInTheSearch` | The pass starts only after a scan, so a new file has no text until the next start |
| `pendingFilesGoOnAfterARestart` | The rest has no text until it changes |
| `linkGoesToItsPage` (`tst_app`) | `file.pdf#page=12` opens page 1, or is not valid |
| `searchResultOpensAtItsMatch` (`tst_app`) | The PDF opens at page 1, and the user looks for the word again |

Add to `tst_screens`: a PDF, the find, the panels, the password, the link question and a broken file.

## Traps

- A `QPdfDocument` belongs to the thread that made it. Make it, use it and destroy it on the engine.
- `QPdfDocument::load(QIODevice *)` reads while the document is open. The device must live as long as
  the document, on the same thread.
- `QPdfLinkModel` and `QPdfBookmarkModel` fill at `setDocument()` or `setPage()`. Read them on the
  engine and send plain structs.
- The rotation of the view is ours: Qt PDF does not know it. Test the selection and the links with a page that has
  a `/Rotate` in the file, and turn the view too.
- A `Flickable` moves its content item under a `PinchHandler`. Use scene positions, as
  `PageView.qml` does.
- `QPdfPageRenderer` has its own thread. Do not use it: it does not know the queue.
- On Android, `qtzettel_formats` links `Qt6::Pdf`, so each program that loads the window gets it. Add
  `libQt6Pdf` to `ApkContentsCheck`, in the form of `app-apk-has-image-plugins` in `tests/CMakeLists.txt`.

## Out of scope

Highlights, notes, forms, signatures, print, spreads, selection over two pages, bookmarks of the user,
and a search that finds text in scanned pages.

## Report back

- The times of `bench_core pdf` for 500 pages: first page, scroll to the end, find, text for the index.
- The time until the text of 100 PDF files with 100 pages is in the index, and the longest wait of a save
  in that time.
- The size of the app before and after, on macOS and on Android.
- The files of `qpdf-reader` whose logic is in the code, for the license list of phase 17.
- The object names of the new screens.
