# Phase 17: closing of version 2

## Goal

After this phase, each new screen is correct at the width of a phone, in both color schemes and with the
touch size. The app runs on Android with each format. README.md gives the measures and the licenses.
These are steps 53 to 55 of version 2.

## Before you start

- Phases 11 to 16 are merged. The branch `phase-17-closing-2` starts from `main`, in the lane `lane-b`.
- Decisions that apply: D16 and D22 to D40.
- Read the reports of phases 13 to 16 (`gh pr view <n>`). They hold the first measures, the object names
  and the open points.
- This phase builds no new function. A defect that needs more than one commit goes to the lead first.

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

Then look at each image by eye, with the save of `QTZETTEL_SHOTS`. The grid, the PDF pages and a zoomed image scroll
sideways on purpose: add their object names to `scrollsSideways`.

Do a check with the keyboard only: open, edit and leave a table. Open a PDF and go to a match. Zoom an
image. The check with the Tab key of phase 10 was not done: do it here for the main window, and report
it.

## Step 54: Android

1. `cmake --workflow --preset android`, then `ctest --preset android-device` on the emulator.
2. Make sure that `ApkContentsCheck` has `libQt6Pdf` and the plugins `qjpeg`, `qgif` and `qsvg`, and `qwebp` and
   `qtiff` if the kit has them. Phases 14 and 16 added them. Bug: the image stays empty on the phone only.
3. By hand on the emulator, with the steps and the result in the report:
   - Import two files from "Downloads" and one from a cloud provider, if one is there.
   - Edit a cell with the keyboard of the screen, with a word that the keyboard completes. Then leave the
     app with the home button, and make sure that the file has the text.
   - Scroll a table and a PDF with one finger. Pinch a PDF and an image.
   - Open a PDF of 100 MB and an image of 100 megapixels, with 2 GB of memory. The app must not stop.
     `adb logcat` shows a stop by the low-memory killer.
   - Sync a repository with a file of each format, against a local remote.

A defect that needs StorageKit or QtUiLib goes to their repository first, as `CLAUDE.md` says.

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

## Known issues to close or to keep

Read the list in the project memory `notes-for-later-phases.md` and in the reports of phases 11 to 16. For
each item, do one of these in the report: fixed here with its commit, or open with its reason. Do not
fix an item that needs more than one hour.

## Report back

- The table of measures, with the targets that are missed.
- The requirements of version 2 that are not met.
- The steps by hand on Android, with their results.
- The list for the next version.
