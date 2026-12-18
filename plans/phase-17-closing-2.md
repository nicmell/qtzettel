# Phase 17: closing of version 2

## Goal

After this phase, each new screen is correct at the width of a phone, in both color schemes and with the
touch size. The app runs on Android with each format. README.md gives the measures and the licenses.
The owner gets one list of the tests that only they can do.
These are steps 53 to 56 of version 2.

## Before you start

- Phases 11 to 16 are merged. The branch `phase-17-closing-2` starts from `main`, in the lane `lane-b`.
- Decisions that apply: D16 and D22 to D40.
- Read the reports of phases 13 to 16 (`gh pr view <n>`). They hold the first measures, the object names
  and the open points. The pull requests are #25 (phase 11), #28 (12), #26 (13), #29 (14), #30 (15) and
  #31 (16).
- This phase builds no new function. A defect that needs more than one commit goes to the lead first.
- The lead corrected this plan against the code at 1560131 and the reports. The sections "At 1560131" hold
  what the code has now.

## Requirements

| ID | Requirement |
|---|---|
| NFR-11 | The app must work on phones and tablets, in split screen, in desktop mode and with hardware keyboards |
| MOD-03 | If a format leaves the build, the app starts and shows the files of that format as other files |
| GRID-01 | A CSV file of 100,000 rows with 12 columns opens in less than 1 s |
| none | The first page of a PDF shows in less than 200 ms |

## Step 53: small screens

`tst_screens` already has the screens that phases 14 to 16 added. Make sure that each one of this list is
there: 360 × 640 with the touch size in both schemes, 800 × 600, and 1280 × 800 in both schemes.

| Screen | States |
|---|---|
| List | Each format, a long file name, the menu "New" with "New table", the menu of a row, a drop on a folder, "Reading 12 files…" |
| Import | The question for a large file, the result, a refused folder |
| Links and sync | "No file has the name data.csv", the text of the server after a refused push |
| CSV | Grid, open cell, error banner, format sheet, "Convert…", file over the limit, empty table |
| PDF | Pages, a page with a rotation in the file, dark pages, find, 10,000 matches, outline, thumbnails, password, link question, loading, unsupported, broken file |
| Image | Still, animated, vector, rotated, zoomed, over the limit, broken |
| Information | The dialog for each format |

| Test | Bug that it catches |
|---|---|
| `noItemIsWiderThanTheWindowAt360` (more rows) | The format bar or the PDF bar is cut on a phone |
| `dialogsAreSheetsUnder600` (more rows) | The password or "Convert…" opens as a small window on a phone |
| `eachScreenLoadsWithNoWarning` (more rows) | A binding fails in one scheme only |
| `documentBarFitsAtEachLook` (more rows) | The bar of a document leaves less than 96 px for its title, also with the touch size at 800 and 1280 px |

### At 1560131

- The screens of `tst_screens` that the table above names: `list`, `list-compact`, `new-menu`, `sidebar`,
  `import-question`, `sync`, `sync-log`, `sync-stopped`, `note-info`, `table`, `table-open-cell`, `table-error`,
  `table-format`, `table-convert`, `table-over-the-limit`, `image`, `image-over-the-limit`, `pdf`, `pdf-find`,
  `pdf-outline`, `pdf-pages`, `pdf-password`, `pdf-link` and `pdf-broken`.
- The states of the table that have no screen yet: the list with a file of each format, a long file name, the
  menu of a row and a drop on a folder; the result of an import and a refused folder; "No file has the name
  data.csv"; the text of the server after a refused push; the empty table; a PDF page with a rotation in the
  file, dark pages, 10,000 matches, loading and unsupported; an image that is animated, vector, rotated, zoomed
  or broken; the information of each format.
- "Reading 12 files…" is the line `readingLine` of the sidebar, not a part of the list.
- "Unsupported" is the state `PdfFile.Unsupported`: Qt PDF gives `UnsupportedSecurityScheme`. If no tool on
  the machine makes such a file, the report says so.
- `documentBarFitsAtEachLook` has two looks of its own with the touch size, at 800 and 1280 px: Android uses
  the touch size at each width. Since 3689b6f, the bar folds its actions into "More" when they leave less than
  96 px for the title (`DocumentPane.folded`).
- `scrollsSideways` holds `codeFlickable`, `tableFlickable`, `editorToolbar`, `breadcrumb` and `searchChips`.
  Add a name only for an item that reaches past the window in a test.

Then look at each image by eye, with the save of `QTZETTEL_SHOTS`. The grid, the PDF pages and a zoomed image scroll
sideways on purpose: add their object names to `scrollsSideways`.

Do a check with the keyboard only: open, edit and leave a table. Open a PDF and go to a match. Zoom an
image. The check with the Tab key of phase 10 was not done: do it here for the main window, and report
it.

## Step 54: Android

1. `cmake --workflow --preset android`, then `ctest --preset android-device` on the emulator.
2. Make sure that `ApkContentsCheck` has `libQt6Pdf` and the plugins `qjpeg`, `qgif`, `qsvg`, `qwebp` and
   `qtiff`. Phases 14 and 16 added them. Bug: the image stays empty on the phone only.
3. By hand on the emulator, with the steps and the result in the report:
   - Import two files from "Downloads" and one from a cloud provider, if one is there.
   - Edit a cell with the keyboard of the screen, with a word that the keyboard completes. Then leave the
     app with the home button, and make sure that the file has the text.
   - Scroll a table and a PDF with one finger. Pinch a PDF and an image.
   - Open a PDF of 100 MB and an image of 100 megapixels, with 2 GB of memory. The app must not stop.
     `adb logcat` shows a stop by the low-memory killer.
   - Open a WebP and a TIFF file.
   - Sync a repository with a file of each format, against a local remote.

A defect that needs StorageKit or QtUiLib goes to their repository first, as `CLAUDE.md` says.

### At 1560131

- `cmake/ApkContentsCheck.cmake` reads the APK in the tests `app-apk-has-image-plugins` (`qwebp` and `qtiff`)
  and `app-apk-has-qt-pdf` (`libQt6Pdf`). The APK of 1560131 also holds `qjpeg`, `qgif` and `qsvg`, which no
  check names: add them to `app-apk-has-image-plugins`.
- The APK holds `libQt6Pdf` also with the PDF format off, because the image plugin `qpdf` of Qt links it. So
  `app-apk-has-qt-pdf` cannot fail while that plugin is in the APK. The image format takes only its own list
  of file types, so it does not open PDF files.
- The device tests of phase 16 pass 56 of 56 on the emulator `Pixel_8a`, which starts with `-memory 2048`.
- The lead does the checks by hand of item 3 with `adb`, because the emulator serves one lane at a time. The
  coder makes the files that they need: a PDF of 100 MB, a JPEG of 100 megapixels, a WebP and a TIFF file,
  with the tools of the repository (`tests/data/pdf/make-pdfs.py`, Qt), not with a new package.

## Step 55: measures, licenses and documentation

Measures with `bench_core` in `build-release/`, in the section "Measures" of README.md:

| Measure | Target |
|---|---|
| CSV 100,000 × 12: open to the first cells, one edit with its save, peak of memory | 1 s for the open |
| CSV 100,000 × 12: merge with one change on each side | none |
| PDF of 500 pages: first page, find, text for the index | 200 ms for the first page |
| Photo of 100 megapixels, JPEG: open | none |
| First scan of 10,000 notes, 500 tables and 100 PDF files: the list, then the end of the second pass | The list: not more than 10% over version 1 with the same notes |
| Search, 95th percentile, with that repository | 100 ms |
| Build: gate from an empty folder, and after a change of `markdownparser.h` | none |
| Size of the app on macOS, and of the APK | none |

If a measure misses its target, find the cause with a profile. Then report the cost of the fix before
you do it.

### At 1560131

- `bench_core` measures with the arguments `large`, `import`, `csv` and `pdf`, and with no argument the
  notes of version 1. It has no measure of an image, no merge of CSV files, and no repository with notes,
  tables and PDF files together. Add these three to `bench_core`, in the form of the others.
- Phase 13 measured the merge of 100,000 rows with one change on each side outside `bench_core`: 175 ms
  median and 200 MB peak, with `-O2` (PR #26).
- Phase 15 measured the CSV table: open to the first cells 120 to 145 ms, an edit with its save 17 to 22 ms,
  the memory of the model with the table 25 MB. After 20 added columns the memory is 426 MB, over the 200 MB
  of plan 15. The cause: the large-block cache of the macOS allocator keeps the freed text of each column
  command, and with `MallocLargeCache=0` the same run holds 64.5 MB. The report gives this miss and its cost.
- Phase 16 measured, with nothing else on the machine: the first page of a PDF of 500 pages 31 to 32 ms, the
  find 1.40 to 1.42 s, the text for the index 1.41 s, 100 PDF files of 100 pages 28.1 to 28.2 s.
- The size of the app on macOS, Release: 26.4 MB with the PDF format off, 28.1 MB with it on, and
  `QtPdf.framework` adds 7.2 MB at a deploy. The workflow `android` makes a Debug APK of 137 MB. Measure a
  Release APK if a configure of `build-android` with `CMAKE_BUILD_TYPE=Release` in another folder makes one;
  else give the Debug size and say so.
- The SBOM files are `qtpdf-6.140.0.spdx.json` (the file name says 6.140.0, not 6.12.0),
  `qtwebengine-chromium-pdf-6.140.0.spdx.json` and `qtimageformats-6.12.0.spdx.json`.
- README.md already names `qpdf-reader`, its license and its files, in the section "PDF". The tables of
  licenses of README.md and of `plans/README.md` need the rows of Qt PDF and Qt Image Formats.

Licenses, in the table of `plans/README.md` and in README.md:

- Qt PDF: LGPL-3.0-only for Qt, with PDFium (BSD-3-Clause and Apache-2.0). Read the SBOM of the Qt
  install in `/opt/qt/6.12.0/macos/sbom/`.
- Qt Image Formats: LGPL-3.0-only, with libwebp (BSD-3-Clause) and libtiff.
- The code from `qpdf-reader`: its repository is under GPL-2.0-or-later. Its one author is the owner, who allowed
  the use in QtZettel on 2026-12-16. README.md says that, with the list of the files. QtZettel has no license
  file: put that point into the report.

Documentation:

- `CLAUDE.md`: folders, conventions and traps of the formats, that a person needs before an edit.
- README.md: what each format does, its limits, "Add a format", and the options `QTZETTEL_FORMAT_*`.
- `TODO.md`: the last steps.
- Make one build with each format off, one at a time, and start the app. Bug: the shell names a format.

No new test. Those are measures and texts.

## Step 56: the tests by hand of the owner

Write `plans/tests-by-hand.md`, and point to it from `TODO.md`. Nobody tested QtZettel against the real GitHub, in version
1 or in version 2: the owner had no token to give. This file is the one list for that, of both versions. Do not do its
tests, and do not look for a token or an account.

The form:

- A list with a checkbox for each test, so that the owner can stop and go on later.
- Each test has its steps with the labels that the app shows now, the result to expect, and what to write down if the
  result is another one. Read the labels in the QML files: phases 12 and 14 moved and renamed some of them.
- Each test names the phase that built the function. A test that needs the one before it says so.
- First the tests of version 1, then the ones of version 2. The second group makes no sense if the sync of the first one
  fails.

The preparation, at the top:

- How to build and start the app.
- A new private repository on GitHub for the tests, with no real notes in it. Some tests break it on purpose.
- The token: the kind, its permissions and its end date. Read them in `plans/phase-8-github.md` and in the code of the
  token page. One more token with no right to make repositories, for test 7.
- The second device: a second clone of the same repository in the app, or the emulator. Make sure that the one that you
  name works, against a local remote.
- At the end: revoke the tokens, delete the test repositories.
- If a test fails, how to tell the versions apart: the same test with version 1, at commit 70b0e6a.

The tests, at least:

| # | From | Test |
|---|---|---|
| 1 | Phase 7 | Connect a repository to a real HTTPS remote with a token. A change goes to the remote, and a change on github.com comes back |
| 2 | Phase 7 | During test 1, the sync never fails with a question for the credentials. libgit2 can ask for them again on each request, and the rule "a second request of one kind fails" then stops each fetch |
| 3 | Phase 8 | Sign in, see the list and its filter, clone a repository, change a note, sync |
| 4 | Phase 8 | Publish a local repository, and make a new private one from the picker |
| 5 | Phase 8 | Sign out. The sync then asks for a sign-in |
| 6 | Phase 8 | Publish with a name that exists on GitHub. Then publish again after a failure: the repository on GitHub stays from the first try |
| 7 | Phase 8 | Publish with a token that cannot make repositories, and sync with a token that ended. The message names the cause |
| 8 | Phase 8 | Rename the repository on github.com, then sync. GitHub answers with a redirect |
| 9 | Phase 9 | Add a key of the key manager to GitHub, and sync over SSH, with the question for the host key |
| 10 | Phase 10 | Tests 3 and 1 on a real Android phone, if there is one |
| 11 | Phase 13 | Two devices change two rows of a CSV file next to each other, offline. Both sync. Both rows stay on both devices |
| 12 | Phase 13 | Two devices change one cell in two ways. The conflict copy is on both devices |
| 13 | Phase 14 | Two devices import a different image with one name. Both images are on both devices |
| 14 | Phase 14 | Import a file of 60 MB: GitHub warns, and the sync goes on. Import a file over 100 MiB with "Import all": the sync shows the text of GitHub. Do this one last, with a repository of its own: its sync stops for good |
| 15 | Phase 16 | A PDF is open on one device, and the other one replaces it. After the sync, the page stays |

Add the items under "By hand" in the reports of phases 11 to 16 (`gh pr view <n>`), and the ones of
`notes-for-later-phases.md` that name the real GitHub. The lead adds these from its notes of phase 14:

- A drag of a photo from Photos into the app, and a drop of a file from Finder, which must copy the file and
  not move it. They need a session with a window, not a GitHub account.
- The checklist of PR #19 of version 1, with a real token.

Then compare each step with the app, up to the point that needs the account: the labels, the buttons and the order. A
step that names a button that does not exist costs the owner more than a missing test.

## Known issues to close or to keep

Read the list in the project memory `notes-for-later-phases.md` and in the reports of phases 11 to 16. For
each item, do one of these in the report: fixed here with its commit, or open with its reason. Do not
fix an item that needs more than one hour. The file is
`/Users/nick/.claude/projects/-Users-nick-Projects-QtZettel/memory/notes-for-later-phases.md`. Read it, and do
not write it: the lead keeps it.

## Report back

- The table of measures, with the targets that are missed.
- The requirements of version 2 that are not met.
- The steps by hand on Android, with their results.
- The number of tests in `plans/tests-by-hand.md`, and the ones that you added to the table of step 56.
- The list for the next version.
