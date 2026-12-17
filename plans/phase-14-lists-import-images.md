# Phase 14: lists, import and images

## Goal

After this phase, the files of each format are in the notes list, in the recent list, in the search
and in the links. The user brings files into a repository with a command or a drop. Images open in
the app. These are steps 43 to 45 of version 2.

## Before you start

- Phases 11 to 13 are merged. The branch `phase-14-lists-import-images` starts from `main`, in the
  main checkout. No other phase runs at the same time.
- Decisions that apply: D24, D25, D33, D34 and D39.
- The component "Qt Image Formats" of Qt 6.12.0 is installed for macOS and for Android arm64-v8a, since 2026-12-16. On
  macOS, a small program read a WebP, a TIFF and a HEIC file of 640 × 480. On Android, the plugins for WebP and TIFF are
  there, with the names `libplugins_imageformats_qwebp_arm64-v8a.so` and `…_qtiff_…`. Nobody ran them yet.
- `QImageReader::format()` is empty for a HEIC file. Take the name of the kind from the extension.
- The component also brings plugins for ICNS, JPEG 2000, TGA and WBMP. They are not in the list of this phase.
- Mockups: the drawings "Immagini" and "CSV" of the version 2 plan. In words:
  - Each row of the list starts with the icon of its format. Under the title is one line of
    description: the preview of a note, "5 columns, 214 rows", or "3024 × 4032, JPEG".
  - The button "New note" becomes "New". Its menu has an entry for each format that can make a file,
    then "Fleeting note", "New folder", a line and "Import files…".
  - An image fills the pane on a neutral background. Its bar has zoom out, the scale, zoom in, fit,
    and rotate. The right panel has one tab, Backlinks.

### Surface of phases 12 and 13

Read from the code of phase 12 at 0d4fb1f. On 2026-12-17 the lead compared it again with `main` at dceca4c, after the
merge of phase 12 (751d159): no name differs. The last fix of phase 12, baf697c, keeps the tab of the right panel by its
name.

- `src/base/` (`QtZettel.Base`): `Workspace`, `WorkspaceModel`, `DocumentSaver`, `FormatViews` and
  `BacklinksPanel.qml`. Markdown sets `FormatView::newLabel` to "New note", and nothing reads it yet.
- `Workspace::documentsChanged()` has no argument today. The models that it loads again, through
  `WorkspaceModel::Reload::Notes`: `NoteListModel`, `SearchResultModel`, `AttributeModel` and `DestinationModel` of
  `src/shell/`, and
  `RecentNotesModel`, `BookmarkModel` and `BacklinkModel` of `src/base/documentlinkmodels.h`.
- `src/shell/`: `NoteListModel`, `NewNoteDialog.qml`, `NoteRow.qml`, `DocumentPane.qml`, `RightPanel.qml` and
  `OpenDocument`, which holds rename, delete, show in folder and leave.
- `src/formats/markdown/`: `LinkRouter` with its `PendingHeading`. `src/core/`: `LinkResolver` and `LinkableNote`.
- `addFormats(registry, views)` in `src/app/formats.cpp` registers Markdown only. `main.cpp` gives the same
  `FormatRegistry` to `Workspace` and to the sync. So when `CsvDocumentFormat` is in `addFormats()`, the sync of the
  app merges CSV files by records, and the image format merges with its own `merged()`.
- `MergedFile` is `{bytes, keepsTheirs}`. `FileVersions` is `{ancestor, ours, theirs}`, and `ancestor` is optional.
- `CsvDocumentFormat` has no view. Its preview is "%1 columns, %2 rows", or the size of the file if it has an error.
  Its text in the index holds the values of the cells.
- Object names: `documentPane` (was `notePane`), `documentTitle` (was `noteTitle`) and `noteView`, which has
  `setEditing` and `openFind`. `createObject` makes the tabs and the buttons of the bar, so that `findChild` reaches
  them.
- "Add a format" in README.md lists the steps of a format.

## Requirements

| ID | Requirement |
|---|---|
| LST-01 | The list shows each file of a registered format, with the icon of the format. The switch "Other files" is for the rest only |
| LST-02 | Pin and bookmark are for notes only. For another document, the entries of the menu are not active |
| LST-03 | The recent list and the search hold documents of each format. A result opens its document |
| LST-04 | A link to a file of a registered format opens it: `[x](file.pdf)`, `[x](../a/photo.png)` and `[[data.csv]]` |
| LST-05 | A link with no extension names a note only |
| LST-06 | The right panel of each document shows the notes that link to it, or that show it as an image |
| LST-07 | A save does not move the list, the search results or the recent list |
| IMP-01 | "Import files…" copies files into the open folder. The file dialog allows more than one |
| IMP-02 | A drop of files on the list does the same. On a row of a folder, the files go into that folder |
| IMP-03 | An import never replaces a file. A name in use gets a number, as a new note does |
| IMP-04 | Before the app imports a file over 100 MiB, it asks. GitHub refuses such a file, and each later sync fails |
| IMP-05 | A failed import leaves no part of a file |
| IMG-01 | The view shows PNG, JPEG, GIF, SVG, BMP, ICO, WebP and TIFF, and HEIC on macOS |
| IMG-02 | The view has fit to window, 100%, zoom with wheel, pinch and keys, and a drag to move the image |
| IMG-03 | A rotation turns the view only. The file does not change |
| IMG-04 | An animated GIF or WebP plays. A tap stops it and starts it again |
| IMG-05 | If an image is too large for the memory limit, the view says so and gives "Show in Finder" |

## Design

### Lists

- `NoteListModel.Kind` becomes `Folder`, `Document` and `File`. A row gets the roles `icon` (a URL
  from `FormatViews`) and `isNote`. `NoteRow.qml` shows the icon before the title.
- A format with no view has no icon of its own. Its rows get the icon `file` of the base. CSV files have that
  one until phase 15.
- `open(row)` sets `documentPath` if `FormatViews` has a view for the format. Else it opens the file
  with the app of the system, as it does for other files. CSV files do that until phase 15.
- `recentNotes(count)` of `LocalState` cuts the list before `Workspace` drops the paths with no index
  row. Ask for more rows until `count` documents are there.
- `CsvDocumentFormat` and the image format join `addFormats()` in `src/app/formats.cpp`. A build can leave
  each of them out, and then its library does not exist. So `src/app/CMakeLists.txt` links a format only if
  its target exists, and `formats.cpp` has the same condition. Phases 15 and 16 use this form.
- A module with QML files joins the modules of the resource map in `src/app/CMakeLists.txt`, with the same condition.
  The test `qmlpreview-maps-app-qml` looks for each QML file under `src/`, and fails without it.

### Lists that stay in place

Today each automatic save emits `documentsChanged`, and the list, the search and the sidebar reset.
The list then jumps to its top while the user writes. Version 1 left this open.

- `documentsChanged` gets a path list: the changed documents, or an empty list for "all".
- For one changed path, a model compares its new rows with its old rows. The rows of a changed
  document give `dataChanged`. A row that moves, comes or goes gives the matching signal. Put this in
  one function, `updateRows()` of `WorkspaceModel`, with the key of a row as its argument: the path for a
  document, the name for a tag. The models of the sidebar read their rows again and use it too.
- The search runs again only if the search view is open, and then uses the same function.

### Links

- `LinkableNote` becomes `LinkableDocument`, with `isNote`. For a document that is not a note,
  `LinkResolver` adds the keys with the extension only. So `[[budget]]` still names `budget.md` with
  `budget.csv` next to it.
- `ResolvedLink::heading` becomes `fragment`. For a note it is a heading, as today.
- `Workspace::openDocument(path, fragment)` replaces the pending heading of `LinkRouter`.
  `documentFragment` gives the text to the view, which reads it at each `documentChanged`. An open of
  the same document with another fragment emits `fragmentRequested`.
- If the target of an invalid link has the extension of a registered format that is not a note format, the
  app offers no new note. It says "No file has the name data.csv". For `[[Meeting 3.5]]` it still offers
  `Meeting 3.5.md`, as version 1 does.
- `NoteMetadata::images` joins the links of the facts, for each image that resolves to a document. An image
  that resolves to nothing gives no link, so that the list of broken links stays as it is. The
  `factsVersion()` of Markdown goes up by 1.
- The links of the index resolve again after the import of a file, as after a new note.
- `BacklinksPanel` works for each document: the index knows the links by the target row.

### The menu "New"

- `NewNoteDialog` becomes `NewDocumentDialog`: title of the dialog and label from the format, then
  the name of the file. For a note it looks as before.
- The entries come from `FormatViews` with a `newLabel`. In this phase that is "New note" only. The
  keys stay: the standard key for New makes a note.

### Import

| Type | Where | Role |
|---|---|---|
| `Importer` | `src/core/importer.{h,cpp}` | Copies one URL into a folder of a `FileStore` |
| `ImportController` | `src/shell/` | The file dialog, the question, the queue and the result |

- `Importer` has two parts. `copy(source, folder, cancel)` reads the source through `StorageKit::File` in parts of
  1 MiB and writes them into a temporary file in the target folder. It flushes that file to the disk, as
  `safeWrite()` does. `place(temporary, name)` takes a free name with `NewOnly`, as `FileStore::create` does,
  and renames the temporary file over that empty file.
- The temporary file has the name form of `safeWrite()`, so the sync ignores it. On an error or a
  cancel, the importer removes the temporary file. It removes the empty file only while its size is 0: another
  program can write into it in that time.
- The name comes from `File::fileInfo()`, with `replaceForbidden()` of `FileNames`. For a `content:`
  URL on Android, the last part of the URL is not the name.
- A folder in a drop is refused with a message. Version 2 imports no folder.
- `copy()` runs on the global thread pool, one file at a time. `place()` and the index row run in
  `Workspace::work()`. A copy in `work()` holds the worker: with a file of 1 GB, each save, each list and the sync
  wait for it.
- A switch of repository, the cancel button and the end of the app set `cancel`.
- `ImportController` first reads the sizes. If a file is over 100 MiB, it asks one question for all
  of them: "Import without them", "Import all" and "Cancel". The text says that GitHub refuses them, that
  the sync of this repository then stops, and that a delete of the file does not help: the commit still
  holds it.
- After the copy of a file from the file dialog, call `FileDialog::releaseGrant()`.
- At the end, a message gives the count. One file of a format with a view opens. Files with no format
  get a message that names the switch "Other files", if that switch is off.
- The drop is a `DropArea` over the list with `keys: ["text/uri-list"]`. While a drag is over it, the
  target folder is highlighted. A drop of a file that is already in the open folder does nothing.

### The message of a refused push

Today a push that GitHub refuses because of a large file runs 4 times. Then the user sees the short
status only, because `onSideband` in `gitrepository.cpp` drops the text of the server.

- Collect the sideband text of a push, 4 KiB at most, and add its lines to the error.
- If the status of the refusal is `pre-receive hook declined`, do not try again.

### The image format

The library `qtzettel_image` in `src/formats/image/`, with the module `QtZettel.Images`.

| Type | Role |
|---|---|
| `ImageFormat` | The `DocumentFormat` with the ID `image` |
| `ImageFile` | A QML type: the URL, the size, the kind and the problem of the open image |
| `ImageView.qml` | The `DocumentView` |

- The extensions are `png jpg jpeg gif svg bmp ico webp tif tiff heic heif`, less the ones that
  `QImageReader::supportedImageFormats()` does not have on this device. So HEIC is an "other file" on
  Android.
- Facts: the file name with no extension, and the preview "3024 × 4032, JPEG" from the header.
  `QImageReader::size()` does not decode the image. `factsLimit()` is the largest `qint64`, because
  the facts read the header only.
- `merged()` gives the local bytes with `keepsTheirs`, also with no ancestor. Today, if two devices import
  a different `IMG_0001.jpg`, or both change one image, one of the two goes out of the folder with no
  message.
- `ImageFile` reads size, orientation and frame count on the global thread pool. Its `kind` is
  `Still`, `Animated`, `Vector` or `Broken`. `Image` gives one error for each cause. So if the header is
  readable, and width × height × 4 bytes is over the limit, the view shows the message of IMG-05. Else it
  says that the file is broken.

| Kind | Shown with |
|---|---|
| Still | `Image` with `autoTransform: true`, `asynchronous: true` and a `sourceSize` of at most 4096 px on a side |
| Animated | `AnimatedImage` with `cache: false` |
| Vector | `Image` with a `sourceSize` of the shown size, at most 4096 px divided by `Screen.devicePixelRatio` on a side. After a zoom, it waits 150 ms and then draws again |

For SVG, Qt multiplies `sourceSize` by the pixel ratio of the window, and for a raster file it does not (measured).
So the size of a vector image is in logical pixels. Over the 4096 px, it is not sharp: a known limit.

Memory, measured on 2026-12-16 with an image of 12,240 × 8,160 pixels:

| Case | Result |
|---|---|
| JPEG, full size | Qt refuses it: over the limit of 256 MB |
| JPEG, scaled to 4096 by the reader | 60 ms |
| PNG, scaled to 4096 | Qt refuses it: the PNG reader decodes the full image first |
| PNG, scaled, with a limit of 1024 MB | 168 ms, 444 MB at the peak, with `QImageReader` alone |
| PNG in a QML `Image`, with a limit of 512 MB | 920 MB at the peak |

- So `main.cpp` sets `QImageReader::setAllocationLimit(512)` on the desktop. On Android the limit
  stays at 256 MB. An image over the limit gets the message of IMG-05.
- At more than 100% of a scaled image, the view is not sharp. This is a known limit. The information
  dialog shows the real size.
- The zoom goes from the fit scale, or 10%, to 800%. It keeps the point under the pointer or between
  the fingers. Copy the method of `keepPoint()` in `PageView.qml` of the repository `qpdf-reader`,
  which is next to this one.
- Keys: the standard keys for zoom in and zoom out, `Ctrl+0` for fit, `Ctrl+1` for 100%. Make sure
  that the Markdown view does not get them at the same time.

## Steps

### Step 43: each format in the lists

| Test | Bug that it catches |
|---|---|
| `listShowsEachFormatWithItsIcon` (`tst_notelistmodel`) | The file shows only with "Other files" on, or with the icon of a note. The test registers a format of its own, with an icon |
| `pinOfATableIsNotActive` | The menu offers a pin that fails |
| `recentListIsFullWithMissingFiles` (`tst_workspace`) | Five opens of deleted files leave the recent list empty |
| `searchFindsACellOfATable` (`tst_searchcontroller`) | The search finds notes only |
| `linkWithNoExtensionNamesTheNote` (`tst_linkresolver`) | `[[budget]]` opens `budget.csv`, because it sorts before `budget.md` |
| `linkToATableOpensIt` (`tst_app`) | A tap offers to create the note `data.csv.md`. CSV has no view yet, so the test sets `QDesktopServices::setUrlHandler` for `file` |
| `linkWithADotInItsNameOffersANote` | `[[Meeting 3.5]]` offers no note, because `.5` looks like an extension |
| `backlinksOfAnImageHaveTheNotesThatShowIt` (`tst_documentindex`) | The tab says that no note uses the image, and the user deletes it |
| `linkToAMissingPdfOffersNoNote` | The app makes `file.pdf.md` |
| `autosaveKeepsThePlaceOfTheList` (`tst_notelistmodel`) | A save resets the model, and the list jumps to its top. The test counts `modelReset` |
| `titleChangeMovesTheRow` | With the sort by title, a changed title leaves the row in its old place |

### Step 44: import

This step is hard: it writes files into the repository of the user.

| Test | Bug that it catches |
|---|---|
| `importNeverReplacesAFile` (`tst_importer`) | `photo.jpg` of the camera replaces the `photo.jpg` of last week |
| `importOfAMissingSourceLeavesNothing` | An empty file stays in the folder after an error |
| `cancelledImportLeavesNothing` | A part of a file goes to the remote at the next sync |
| `largeFileAsksFirst` (`tst_app`) | A file of 120 MiB goes in with no question, and each sync fails. The test uses a sparse file |
| `dropOnAFolderGoesIntoIt` (`tst_app`) | The file goes to the open folder |
| `saveRunsDuringAnImport` (`tst_app`) | A save waits until a large file is copied |
| `importedNoteIsInTheSearch` | The index does not know the file until the next scan |
| `refusedPushShowsTheTextOfTheServer` (`tst_sshtransport`) | The user sees "pre-receive hook declined" only. The remote has a hook. The test needs the `sshd` of that file: libgit2 runs no hook for a remote that is a folder |

### Step 45: images

| Test | Bug that it catches |
|---|---|
| `photoStandsUpright` (`tst_imageview`) | A photo with EXIF orientation 6 lies on its side, or its size has width and height exchanged |
| `imageOverTheLimitSaysSo` | The pane is empty. The test sets a limit of 1 MB |
| `brokenImageSaysSo` | A text file with the name `a.png` shows an empty pane |
| `vectorIsSharpAfterAZoom` | An SVG keeps the pixels of its first size, or goes empty at 800%. The test runs with `QT_SCALE_FACTOR=2`: with a ratio of 1, the second bug does not show |
| `zoomKeepsThePointUnderThePointer` | The image jumps at each step of the wheel |
| `changedImageShowsAgain` | A sync changes the open file, and the view shows the old pixels: the URL is the same, so `Image` does not load again |
| `sameNameOnTwoDevicesKeepsBoth` (`tst_gitrepository`) | Two devices import a different `IMG_0001.jpg`, and one photo goes out of the folder |

Add the new screens to `tst_screens`: the list with each format, the menu "New", the question of the
import, an image, and an image over the limit.

## Traps

- `Image` keeps its pixels in a cache with the URL as its key. Set `cache: false`. It also does not load
  again for the same `source`: set it to empty first.
- `sourceSize` on an `Image` makes a raster image smaller, but never larger.
- A `DropArea` gets `drop.urls`. Call `drop.accept(Qt.CopyAction)`. Else Finder can move the file.
- On macOS, a drag of a photo from Photos gives a promise of a file and no URL. Report what happens.
  Do not build support for it in this phase.
- On Android, a program gets the image plugins only if it links Qt Gui, and the new plugins only if the
  APK holds them. Add the two plugins to `ApkContentsCheck`.
- `QImageReader::supportedImageFormats()` loads the plugins. Call it one time, at the registration.
- The limit of `QImageReader` is for the process. It also covers the images in notes.
- A picked file on Android can be a stream with no size. A size of 0 or less is "unknown": count the
  bytes during the copy, and stop at 100 MiB with the question.

- The libc++ of NDK 27 has no `std::ranges::iota`, but the gate on macOS builds it, and clang-tidy refuses
  `std::iota`. Use `std::ranges::copy(std::views::iota(a, b), out)`. Only the workflow `android` finds this.

## Out of scope

- Changes to an image, a gallery, arrows to the next image of the folder.
- Import of folders, and drops from a browser that give no file.
- Git LFS.

## Report back

- Under "By hand": a push of a file over 100 MiB to the real GitHub, and the text that the user sees.
- The new roles of the list models, and the signature of `documentsChanged`.
- `openDocument(path, fragment)`, `documentFragment` and `fragmentRequested`, for phase 16.
- The time of an import of 1 GB, and the peak of memory.
- The object names of the new screens.
- The time that `autosaveKeepsThePlaceOfTheList` saves: sidebar with 1,000 tags, before and after. It
  was 292 ms for each save.
- What each format had to change in the shell. The target is nothing. Each change is a defect of the
  contract: say how phases 15 and 16 avoid it.
