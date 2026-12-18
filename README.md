# QtZettel

A note app for Markdown files, in Qt Quick, for macOS and later Android. The notes of a repository
are files in a folder of the app. The app lists, shows, edits and searches them, and follows the
links between them. It syncs a repository with a Git remote over HTTPS or SSH, and with GitHub
through a personal access token.

## Data

The app keeps its data in `~/Library/Application Support/QtZettel`:

| Path | Content |
|---|---|
| `repositories/<id>/` | The notes of a repository, its `.qtzettel/config.json` and its `.git/` |
| `repositories.json` | The list of the repositories, with their sync configuration |
| `index/<id>.sqlite` | The search index of a repository. The app builds it again from the notes |
| `state/<id>.sqlite` | Open counts, recent notes and the places of the editor |
| `trash/<id>/` | The recycle bin of a repository |
| `snippets.json` | The text snippets |
| `keys.json`, `.ssh/known_hosts` | The public parts of the SSH keys, and the host keys that the user trusted |
| `logs/<id>.log`, `logs/<id>.1.log` | The sync log of a repository, and the log before it |

Tokens, private keys and passphrases are in the keychain, not in these files. The configuration of
the app is in `QtZettel.ini`, in the folder of `QStandardPaths::AppConfigLocation`.

## Build

QtZettel needs Qt 6.12.0 for macOS with Qt Svg and its Qt Creator, CMake and Ninja. It also needs
OpenSSL 3 from Homebrew (`brew install openssl@3`) and npm 11.10 or later. Use CMake 3.28 to 3.30, or CMake 4.0 or
later.

```sh
git clone --recurse-submodules git@github.com:nicmell/qtzettel.git
cd qtzettel
(cd external/qtuilib && npm ci --omit=dev)
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The app takes its icons from the npm package `@phosphor-icons/core` of QtUiLib, at the version of
the lock file of QtUiLib. Each checkout runs `npm ci --omit=dev` in `external/qtuilib` one time,
before its first configure. Without the package, the configure stops with a message.

The app is `build/src/app/QtZettel.app`. If Qt is not on the `PATH`, set `QT_ROOT_DIR` to it,
such as `/opt/qt/6.12.0/macos`.

The presets find OpenSSL at `/opt/homebrew/opt/openssl@3`. A configure without the presets stops
unless it passes `-DOPENSSL_ROOT_DIR=/opt/homebrew/opt/openssl@3`. Without it, CMake can find
another OpenSSL of Homebrew first, such as `openssl@4`, and the project takes only OpenSSL 3.

CMake 3.31 does not work with the presets. It deprecates the CMake versions under 3.10, which
libssh2 and libgit2 ask for, and the presets make that warning an error. CMake 4.0 and later read
`CMAKE_POLICY_VERSION_MINIMUM`, which gives both libraries the policies of CMake 3.10.

The `dev` preset defines `QT_QML_DEBUG`, which the QML live preview in `.mcp.json` needs. Do not
ship that app: when it starts with `-qmljsdebugger`, its QML debug service opens a port.

### CLion

`.run/` holds two run configurations that CLion reads:

- "QtZettel macOS" builds and runs the target `QtZettel` in the CMake profile `dev`, which CLion
  makes from the preset. The profile takes `QT_ROOT_DIR` from the environment that CLion loads
  from the shell. Set the CMake of the CLion toolchain to `/opt/homebrew/bin/cmake`, the CMake of
  the presets, so that CLion and the command line share `build/`.
- "QtZettel Android" runs `.run/android.sh`. The script builds the APK of the app with the preset
  `android`, and installs it on the device or emulator that `adb` reaches. With no device, it
  starts the emulator `QTZETTEL_AVD`, by default `Pixel_8a`. Then it starts the app and prints its
  log until you stop it. The run configuration sets `QT_ROOT_DIR`, `ANDROID_HOME`, `JAVA_HOME` and
  `PATH`. The script also runs from a terminal.

## Android

The `android` preset builds the APKs of the app and of the tests for Android arm64-v8a, in
`build-android/`. It needs these parts:

- Qt 6.12.0 for Android arm64-v8a, beside the Qt for macOS. The preset takes its toolchain file
  from `$QT_ROOT_DIR/../android_arm64_v8a`, so `QT_ROOT_DIR` must be set.
- The Android SDK at `ANDROID_HOME`, with the NDK `27.2.12479018`. Qt 6.12.0 for Android is built
  with this NDK.
- JDK 17 or later for Gradle. JDK 17 and JDK 21 work.
- The OpenSSL 3 of [android_openssl](https://github.com/KDAB/android_openssl) of KDAB, in
  `$ANDROID_HOME/android_openssl`. Qt Network loads the same two libraries, `libssl_3.so` and
  `libcrypto_3.so`, so the APK has one OpenSSL. On 2026-12-11 its last commit was `b71f147`, with
  OpenSSL 3.1.8.

```sh
git clone https://github.com/KDAB/android_openssl $ANDROID_HOME/android_openssl
cmake --workflow --preset android
ctest --preset android-device
```

The workflow `android` configures and builds `build-android/`. Then it runs the tests that need no
device, such as the tests that read the APK of the app. `ctest --preset android-device` runs every
test. It runs each test program with `androidtestrunner`, on the emulator or the device that `adb`
reaches. Start the emulator first, for example with `emulator -avd <name> -no-window`.

## Checks

```sh
cmake --workflow --preset gate
```

The gate builds `build-gate/` with AddressSanitizer, UBSan and clang-tidy. Then it runs the tests,
clang-format, clazy, qmlformat and qmllint. The pre-push hook runs it, and then the workflow
`android` of the section "Android".

## Formats

A format reads, shows and indexes one kind of file. The app has four:

| Format | Folder | Files | Option | Section |
|---|---|---|---|---|
| Markdown | `src/formats/markdown/` | The notes | None: each build has it | This file, from the top |
| CSV | `src/formats/csv/` | Tables, shown in a grid and edited cell by cell | `QTZETTEL_FORMAT_CSV` | "Tables" |
| Image | `src/formats/image/` | The images that the readers of the device know | `QTZETTEL_FORMAT_IMAGE` | "Images" |
| PDF | `src/formats/pdf/` | PDF files, with find, the outline and the pages | `QTZETTEL_FORMAT_PDF` | "PDF" |

Each option is on by default. A configure with `-DQTZETTEL_FORMAT_<NAME>=OFF` leaves the format out:
its files then show in the list only with the switch "Files of other types", and the app of the
system opens them. The index reads the facts of a note or a table up to 16 MiB, and the name only
of a larger file. Each section lists the other limits of its format.

## Add a format

A format is a static library with a QML module of its own. The fake format of the tests, in
`tests/fakeformat/`, is the smallest example.

1. Make the folder `src/formats/<name>/`. Add it to the root `CMakeLists.txt`, after `src/base`.
2. In its `CMakeLists.txt`, call `qtzettel_add_format(<name> SOURCES … QML_URI QtZettel.<Name>
   QML_FILES … ICONS …)`.
3. Write a subclass of `DocumentFormat`: the ID, the extensions and the facts for the index. If
   the facts take long to read, `readsFactsLater()` gives true: see the section "Second pass".
4. Write the view, a QML file with the root `DocumentView`. It reads the file with
   `Workspace::work()`, and saves it with a `DocumentSaver`.
5. If the format needs them, write the panels of the right panel (`DocumentPanel`), its section of
   the configuration page (`ConfigurationSection`) and its pages (`FormatPage`).
6. Write a function that gives the `FormatView` of the format. Its URLs have the form
   `qrc:/qt/qml/QtZettel/<Name>/<File>.qml`.
7. In `addFormats()` of `src/app/formats.cpp`, add the format to the registry and its view to
   `FormatViews`, inside `#ifdef QTZETTEL_FORMAT_<NAME>`: a build with the option off has no
   library of the format.
8. In `src/app/CMakeLists.txt`, add `<name>` to the list of the loop that links each format to
   `qtzettel_formats`. The loop defines `QTZETTEL_FORMAT_<NAME>`, links the plugin, and adds the QML
   module to the resource map of qmlpreview.

A format with no view has no icon: its rows in the notes list get the icon of a file, and the app
of the system opens its files.

The configure makes the option `QTZETTEL_FORMAT_<NAME>`, and the test `qmllint:<name>`. Configure
one time with the option off, and make sure that the build and the tests pass.

## Images

The image format, in `src/formats/image/`, shows the files that the image readers of the device
know. So HEIC is an image on macOS, and another file on Android.

The readers of Qt refuse an image that is over a memory limit. The PNG reader decodes the full
image before it scales it, and a QML `Image` holds more memory than the reader alone. Measured on
2026-12-16 with an image of 12,240 × 8,160 pixels:

| Case | Result |
|---|---|
| JPEG, full size | Qt refuses it: over the limit of 256 MB |
| JPEG, scaled to 4096 by the reader | 60 ms |
| PNG, scaled to 4096 | Qt refuses it: the PNG reader decodes the full image first |
| PNG, scaled, with a limit of 1024 MB | 168 ms, 444 MB at the peak, with `QImageReader` alone |
| PNG in a QML `Image`, with a limit of 512 MB | 920 MB at the peak |

So `main.cpp` sets a limit of 512 MB on the desktop, and Android keeps 256 MB. The limit is for
the process, so it also covers the images in notes. The view says when an image is over it.

Known limits: the view shows a still image at 4096 pixels on a side at most, so it is not sharp
over 100% of a larger image. A vector image draws at 4096 pixels of the device on a side at most.

## Tables

The CSV format, in `src/formats/csv/`, shows a CSV file in a grid, and the user edits its cells. The
section "Editing and writing" of `plans/csv/csv-in-qtzettel.md` has the commands. The menu of the
document holds them, and so does the menu of a row, a column or a cell: a right click, or a long press
on a touch screen. The keys:

| Command | Key |
|---|---|
| Move rows up or down | Alt+Up, Alt+Down |
| Move columns left or right | Alt+Left, Alt+Right |
| Clear | Delete, and Backspace on macOS |
| Rename a column | Enter on a selected title |
| Copy, cut, paste, undo, redo, select all | The standard keys of the platform |

The bar at the bottom of the grid shows the format of the file: the encoding, the separator, the
quotes, the decimal sign and the header. A change there reads the file again in the new format, and
the app keeps that format for the file. "Convert…" writes a copy in another format, and the file
stays as it is.

Known limits: the view does not read a file over 50 MiB. The undo history keeps 100 commands, and
fewer when their changes hold over 64 MiB. A sync merges the changes of two devices to a table of up
to 16 MiB. With a larger version, it keeps both files: the merge holds about 12 times the file in
memory.

## PDF

The PDF format, in `src/formats/pdf/`, shows PDF files with Qt PDF. Qt PDF has one lock for the
process, and the lock is not fair: the thread that just let it go takes it again. Measured on
2026-12-16 with Qt 6.12.0, a thread that asked for the lock waited 5.1 s while another thread drew
pages with no pause. With a pause of 1 ms between two pages, it waited 6.5 ms.

So one thread, `PdfEngine`, makes each call to Qt PDF for the views, and the GUI thread makes none.
The engine sleeps for 1 ms after each task of a file that has a document before or after the task,
so that another thread also gets the lock. A task of a file with no document calls no function of
Qt PDF, so it gets no pause.

Qt PDF reads the error of a failed load from a state of the process, after it lets its lock go
(`updateLastError()` in `qpdfdocument.cpp`). So two loads at once can swap their errors: a locked
file shows as damaged, or a damaged file asks for a password. `PdfEngine::loadAlone()` holds a
lock of its own for the time of a load, and each load of the app goes through it, in the engine
and in the second pass. Measured on 2026-12-18, four threads read damaged files while the engine
loaded a locked file for 1 s. Without that lock, 1 to 9 of about 680 loads of the engine gave no
password question, and 1 to 6 of about 11,000 reads gave "Locked", in each of 10 runs. With it,
none did, and the engine made about 715 loads.

`qAddPostRoutine()` destroys the engine at the end of the `QApplication`, after the QML engine. A
static object goes after the lock of Qt PDF, which is a static object too. The last `QPdfDocument`
then uses a lock that is gone.

`PdfFile` reads a file of at most 64 MiB into memory. The checkout of libgit2 can write into a file
that exists (`O_TRUNC`, `checkout.c:1544`), so an open document can read two versions of a file. The
engine opens a larger file at its path, through `StorageKit::File`. Known limit: a sync can change
a file over 64 MiB under its open document, until the load after the sync.

The view takes its logic from `PageView.qml`, `PageDelegate.qml`, `ViewState.qml` and
`LinkDialog.qml` of qpdf-reader, a reader of the owner of QtZettel under GPL-2.0-or-later, which
the owner allowed in QtZettel on 2026-12-16. A mouse drag selects text and a finger drag scrolls,
because the column takes no mouse button (`acceptedButtons` of `Flickable`). `getSelection()` of
Qt PDF adds the last character by its x only, which is wrong on a page that the file turns, so
`PdfSelection` picks the last character of a selection itself.

`PdfFinder` reads the text of one page at a time on the engine, from the current page on, so the
first match shows soon and a new term drops the old run. The images of the tab Pages wait in the
lane of the thumbnails, after the pages in view. The images, the links and the matches of a page
out of view, as in the cache of the column, wait behind those of the pages in view. The links
and the matches of a page whose view goes are dropped. `PdfLastPlace` writes the place of the
view 1 s after its last change, at the path of the document at the time of the write, and at
once before a rename or a move.

A link to `x.pdf#page=12` opens page 12. A result of the search opens its PDF file with the
fragment `search=<term>`, and the view starts the find with the first word of the query.
`PdfFile` asks for the fragment of an open when the read of the file comes, and at
`Workspace::fragmentRequested`. The view shows the page or the find when its pages are there and
the last place is back. A request in the handler of `documentChanged` went to the file before
when `PdfFile` connected before `PdfLastPlace`, as with `PdfLastPlace` first in `PdfView.qml`.

Under 600 px, the bar of a PDF file keeps the page and Find, and its menu holds the zoom. With the
zoom buttons on the bar, the menu button was at 334 to 382 px in a window of 360 px. At any width,
the menu holds fit width, fit page, rotate and dark pages: with them on the bar, the title had no
width at 800 and at 1280 px. It has 121 and 124 px now. The question
of a web link shows the whole address in a label. A text field scrolls a long address to its end,
so its host does not show.

## Second pass

A format can read its facts later: `DocumentFormat::readsFactsLater()` gives true, as for PDF
files. The scan, an import, a new file and a sync then store such a file with its name only, as
pending, so that the list shows at once. The column `pending` of `documents` marks it.

`Workspace` then reads the pending files one at a time, in the order of their paths. It reads the
facts on the global thread pool, and writes the row on the worker thread. So a save waits for the
write of one row at most. The row gets the stamp that the file had before the read. If the file
changed in that time, it stays pending, and the pass reads it again. If a read fails, the pass
leaves that file until its next run. The sidebar shows "Reading 12 files…" while the pass runs.

A switch of repository and the end of the app stop the read, and the rest stays pending until the
next start. A sync does not stop it: with "Sync after a save", the pass would never end. The
destructor of `Workspace` waits for each read that still runs, also for a read that a switch
stopped. A read uses its format, and `main.cpp` destroys the formats before the end of the global
thread pool.

`PdfFormat::readFacts()` loads the file in its own `QPdfDocument` on the thread of the pass,
through `PdfEngine::loadAlone()`: "PDF". It pauses for 1 ms after each page, so that the engine
also gets the lock of Qt PDF, and it stops between two pages when the read is cancelled. A file
with a password gets its name and the preview "Locked", and does not stay pending.

## Measures

`build-release/tests/bench_core` prints these numbers. It is not a test of the gate. Build it on a
release build:

```sh
cmake --preset dev -B build-release -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS= -DQTZETTEL_LINT=OFF
cmake --build build-release --target bench_core
QT_QPA_PLATFORM=offscreen build-release/tests/bench_core
```

The repository has 10,000 notes of about 300 words in 10 folders, with 1,000 tags, from a fixed
seed. Measured on 2026-12-12 on an Apple M5 with 16 GB, macOS 26.6.2, release build, offscreen.
The list and the scan of 200 MB were measured again on 2026-12-17, after phase 11, and the sidebar,
the save and the import in phase 14. The PDF files were measured in phase 16, with `bench_core pdf`.
On 2026-12-18, with version 2 on the same Mac, the first scan of the same notes took 3.57 to 3.59 s
in three runs, against the 3.6 s of version 1.

| Measure | Target | Result |
|---|---|---|
| First scan of 10,000 notes | none | 3.6 s |
| Scan again with no change | under 2 s | 0.36 s |
| Scan again after a change of 10 notes | under 1 s | 0.34 s |
| Search `alpha beta`, 9,967 hits, 50 runs | 95th percentile under 100 ms | median 26.9 ms, 95th percentile 28.1 ms |
| Search `alpha OR beta`, 708 hits | 95th percentile under 100 ms | median 4.9 ms, 95th percentile 5.0 ms |
| Search `alpha -beta`, 9,581 hits | 95th percentile under 100 ms | median 24.6 ms, 95th percentile 25.0 ms |
| Search `alph*`, 9,387 hits | 95th percentile under 100 ms | median 25.3 ms, 95th percentile 25.7 ms |
| Search `#tag`, 14 hits | 95th percentile under 100 ms | median 0.8 ms, 95th percentile 0.9 ms |
| Search for a word in every note, 10,000 hits | 95th percentile under 100 ms | median 25.5 ms, 95th percentile 25.9 ms |
| List of a folder of 1,000 notes, each of the six sort keys | under 50 ms | 1.7 to 1.8 ms |
| Read, parse and build the view model of a note of 5 MB, 26,015 rows | none | 504 ms |
| Open a note of 5 MB in the editor, to the first frame | none | 4.3 s |
| A key in the editor in a note of 5 MB | none | 17.6 ms, 23.9 ms to the next frame |
| Sidebar with 1,000 tags, from the load of the window | none | 608 ms |
| Sidebar rebuild after a change of every document | none | 282 ms |
| Each model after the save of one note, to the next frame | none | 25 ms. Before phase 14, 306 ms: each save listed each folder of the repository for the picker of "Move to" |
| Scan of a repository with one note of 200 MB | none | 0.6 ms: the note is over the limit of 16 MiB, so the scan reads only its name. Version 1 took 23.0 s, with a peak of 5.7 GB of memory |
| Import of a file of 1 GB, with `bench_core import` | none | 0.23 s, with a peak of 35 MB of memory for the process. The bench writes the file just before, so its read comes from the cache of the system |
| Text of a PDF file of 500 pages in the index, from the open of the repository | none | 1.4 s in each of three runs. With a save every 50 ms, the longest wait of a save was 9 to 35 ms |
| Text of 100 PDF files of 100 pages in the index, from the open of the repository | none | 28.1 to 28.2 s in three runs, about 2.8 ms for each page. With a save every 50 ms, the longest wait of a save was 13 to 18 ms. Nothing else ran on the machine |
| Open a PDF file of 500 pages, to its first page | none | 32 ms |
| Go to the last page of a PDF file of 500 pages | none | 20 ms |
| Find through each page of a PDF file of 500 pages | none | 1.4 s. The find starts at the current page |

In a release build, the app for macOS is 26.4 MB with the option `QTZETTEL_FORMAT_PDF` off, and
28.1 MB with it on. A deploy also adds `QtPdf.framework`: 7.2 MB for arm64 and 9.1 MB for x86_64.
Again on 2026-12-18, in MiB of the binary: 28.3 with each format, 26.9 without CSV, 28.0 without
images and 26.6 without PDF. The APK for arm64-v8a is 142.6 MB in the Debug build and 109.9 MB in
a Release build, unsigned. The library of the app is 41.5 MB of the first and 26.6 MB of the
second.

The gate from an empty folder took 462 s on 2026-12-18: 10 s for the configure, 228 s for the
build at 2.36 GB of peak memory for one process, and 224 s for the tests. After a change of
`markdownparser.h`, the build took 15 s and the tests 208 s. The tests run 8 at a time, and the
longest one, `tst_screens`, sets their time: 192 s alone, 201 to 236 s in the gate.

`bench_core csv` measures a table of 100,000 rows with 12 columns, 8 MB, from a fixed seed. Measured
on 2026-12-17 on the same Mac, release build, offscreen:

| Measure | Target | Result |
|---|---|---|
| Open in the main window, to the first frame with cells | 1 s | 124 ms |
| First scroll to the end of the table, to the next frame | none | 15 ms |
| One edit of a cell with its save, to the file | none | 21 ms |
| Select All, to the next frame | none | 41 ms |
| Copy of all the rows after Select All | none | 119 ms |
| Delete rows of all the rows, to the next frame | none | 57 ms |
| Read into the model | part of the 1 s of the open | 20 ms |
| One edit of a cell in the model | 1 ms | median 0.003 ms |
| One move of a row in the model | 1 ms | median under 0.001 ms |
| One added column | 100 ms | median 47 ms, 95th percentile 56 ms |
| `bytes()` of the table | 16 ms | median 4.5 ms |
| Memory of the model with the table, over the memory before | 100 MB | 25 MB |
| The same after 20 added columns | 200 MB | 426 MB, and 64 MB with `MallocLargeCache=0`. Again on 2026-12-18: 426.1 to 426.2 MB in three runs |

The memory is the footprint of the process. After 20 added columns, the table and its history hold
about 64 MB. The rest is the cache of large blocks of the allocator of macOS: each column command
writes its text into one block of about 20 MB, and the allocator keeps the blocks that the history
frees.

`bench_core merge`, `bench_core image` and `bench_core mixed` measure a merge of tables, a photo and
a repository of notes, tables and PDF files. Measured on 2026-12-18 on the same Mac, release build,
offscreen, with nothing else on the machine, three runs each:

| Measure | Target | Result |
|---|---|---|
| Merge of a table of 100,000 rows × 12 columns with one change on each side, 10 merges | none | median 90 to 95 ms, 95th percentile 99 to 101 ms. The peak of memory is 101 MB over the memory before |
| Open a JPEG of 100 megapixels, 10,000 × 10,000 pixels, 28 MB, to the first frame with the image | none | 377 to 378 ms. The photo holds 162 MB more memory while it shows |
| First scan of 10,000 notes, 500 tables of 200 rows × 8 columns and 100 PDF files of 100 pages: the list | not more than 10% over version 1 with the same notes: 3.96 s | 3.98 to 4.11 s in six runs: missed |
| Second pass of the 100 PDF files of that repository, from its open | none | 30.4 to 31.2 s. With a save every 50 ms, the longest wait of a save was 38 to 60 ms |
| Search with that repository, each form of the first table, 50 runs | 95th percentile under 100 ms | two words 2.41 s, a word in every note 1.48 s, a prefix 209 to 213 ms, `OR` 150 ms, an exclusion 35 ms, a tag 0.9 ms: missed |

The list misses its target because of the tables. The 10,000 notes alone take 3.60 s with the
formats of the app, the 100 PDF files alone 11 ms, because the scan stores their names only, and
the 500 tables alone 0.39 to 0.43 s. A profile of a scan of 8,000 tables gives about 80% of the
time to the write of the text of the cells into the index of SQLite, and about 15% to the read of
the CSV files. A table of 200 rows × 8 columns has about five times the text of a note. A fix that
keeps each cell in the search has no small form. An index of fewer cells would lose the search of
the others.

The search misses its target because of the snippets of the PDF files. With no snippet, each form
takes 24 ms or less at the 95th percentile. Before the second pass, with the PDF files by their
names only, the search of two words takes 38 ms with the snippets. A search gives a snippet to its
first 200 rows, and the function `snippet()` of FTS5 reads the whole text of each of those
documents again: about 24 ms for a PDF file of 100 pages. The newest files come first, so here
the first 200 rows hold the 100 PDF files. The fix: give a snippet only to the rows that the list
shows, on request. That changes the index, the model of the search and the list: some hours. A
snippet from the start of a large document only would be small, but it would lose the snippet of
a match further in.

A search gives a snippet to its first 200 rows only. With a snippet for each row, the search of
9,967 hits took 216 ms at the 95th percentile, and 25 ms with no snippet. A later row shows the
preview of its note.

In version 1, the emulator was a Pixel 8a with 2 GB, with `bench_core large`. There the
low-memory killer stopped the scan of the note of 200 MB before it gave a number. The scan then
used about 1.4 GB of RSS and 1.5 GB of swap.

## Dependencies

| Dependency | Folder | License |
|---|---|---|
| [QtUiLib](https://github.com/nicmell/qtuilib) | `external/qtuilib` | BSD-3-Clause, the licenses of Qt for the files that come from Qt, and the SIL Open Font License for the Lato font |
| [StorageKit](https://github.com/nicmell/StorageKit) | `external/storagekit` | No license file |
| [libgit2](https://github.com/libgit2/libgit2) | `external/libgit2` | GPL-2.0 with a linking exception, and the licenses in its `COPYING` for the bundled code |
| [libssh2](https://github.com/libssh2/libssh2) | `external/libssh2` | BSD-3-Clause |
| [md4c](https://github.com/mity/md4c) | `external/md4c` | MIT |
| [QtKeychain](https://github.com/frankosterfeld/qtkeychain) | `external/qtkeychain` | BSD-3-Clause |
| Qt 6.12 | installed | LGPL-3.0, GPL or commercial |
| Qt PDF 6.12.0 | installed, with Qt | LGPL-3.0-only, GPL or commercial. It holds PDFium (BSD-3-Clause), with Abseil (Apache-2.0), FreeType, ICU, libjpeg-turbo, libpng, zlib and fast_float under their own licenses |
| Qt Image Formats 6.12.0 | installed, with Qt | LGPL-3.0-only, GPL or commercial. It holds libwebp (BSD-3-Clause) and libtiff (the libtiff license) |
| qpdf-reader | its logic in `src/formats/pdf/`: section "PDF" | GPL-2.0-or-later. Its one author is the owner of QtZettel, who allowed the use on 2026-12-16 |
| OpenSSL 3 | installed: from Homebrew on macOS, from [android_openssl](https://github.com/KDAB/android_openssl) on Android | Apache-2.0 |
| [Phosphor icons](https://github.com/phosphor-icons/core) | `external/qtuilib/node_modules/@phosphor-icons/core`, which `npm ci` installs | MIT. The app ships the license as `icons/LICENSE` of its resources |
| [Agent skills of Qt](https://github.com/TheQtCompanyRnD/agent-skills) | `.claude/skills`, `.claude/agents` | BSD-3-Clause |

The SBOM files of the Qt install, in `/opt/qt/6.12.0/macos/sbom/`, list the licenses of Qt PDF
and Qt Image Formats: `qtpdf-6.140.0.spdx.json`, `qtwebengine-chromium-pdf-6.140.0.spdx.json` and
`qtimageformats-6.12.0.spdx.json`. The file names of Qt PDF say 6.140.0, for Qt 6.12.0.

QtZettel itself has no license file.

The six libraries in `external/` are git submodules. QtUiLib and StorageKit are pinned to a
commit, and the other four to a release tag: libgit2 `v1.9.7`, libssh2 `libssh2-1.11.1`, md4c
`v0.6.0` and QtKeychain `0.18.0`. The agent skills are a copy of four skills and two agents of
commit `6b14b70`. `git log -- .claude` lists the changes for this project.
