# Phase 9: closing

## Goal

After this phase, each screen is correct at the width of a phone and in both color schemes. The
README gives the numbers of the measures for scan, search and large files. These are steps 32 and 33 of the
version 1 plan.

## Before you start

- Phases 0 to 8 are merged.
- Decisions that apply: D16 and D17.
- Read the reports of phases 2, 4, 5, 6 and 7. They hold the first numbers.

## Requirements

| ID | Requirement |
|---|---|
| NFR-04 | Search must return results with no wait that the user notices. The sources give no number. |
| NFR-05 | The notes list must read only the start of each note for its preview, so that large repositories scroll without delay. |
| NFR-06 | The app must open and edit large text files. |
| NFR-11 | The app must work on phones and tablets, in split screen, in desktop mode and with hardware keyboards. |

## Step 32: small screens

### Screenshot test

Add `tests/tst_screens.cpp`. It follows `tst_gallery.cpp` of QtUiLib:

- It sets the window size before the load, with `engine.setInitialProperties()`.
- It grabs the window with `grabWindow()`.
- With the environment variable `QTZETTEL_SHOTS` set to a folder, it saves each image there. With
  no variable it saves nothing.

The test builds one repository in a temporary folder. The repository has folders, about 30 notes,
tags, links, and one long note with each element of the dialect.

Sizes and schemes:

| Size | Component size | Color schemes |
|---|---|---|
| 360 by 640 | `ControlSize.Touch` | Light and dark |
| 800 by 600 | Default | Light |
| 1280 by 800 | Default | Light and dark |

Screens:

- Notes list in its three layouts, with a selection, and with the left drawer open.
- A note in view mode, with the right panel on each of its four tabs.
- A note in edit mode, with the toolbar, a picker, the find bar and focus mode.
- Search results, and the tags page.
- The repositories page and the form, the configuration page, the recycle bin.
- Git setup, the sync page, the log, the commits, the key manager, the GitHub account page and
  the repository picker.
- Each dialog: new note, rename, delete, note information, conflict copy, sync stopped, host key.

### Tests

| Test | Bug that it catches |
|---|---|
| `eachScreenLoadsWithNoWarning` | A screen prints a QML warning at 360 px, such as a binding loop |
| `noItemIsWiderThanTheWindowAt360` | A row, a toolbar or a dialog is wider than a window of 360 px |
| `dialogsAreSheetsUnder600` | At 360 px a dialog opens as a centered window of 520 px |

The second test walks the visible items of each screen. It skips the content of items that scroll
sideways on purpose: code blocks, tables, the editor toolbar and the breadcrumb.

### Review by eye

Look at each image. Fix each of these:

- Text that is cut, or text over other text.
- A touch target under 48 px at the touch size.
- A bar under the status bar or under the keyboard area. QtUiLib adds the safe area margins to
  `Drawer`, `BottomSheet`, `ToolBar` and `NavigationBar`. Our own bars must do the same.
- A color that is not readable in the dark scheme. Each color must come from `Theme.maps`.
- A screen that the Tab key cannot move through on desktop.

Put the folder of images in the pull request description, not in the repository.

## Step 33: measures

Add a helper that builds a repository of 10,000 notes of about 300 words each, from a fixed seed.
Add a program `tests/bench_core.cpp` that prints these numbers:

| Measure | Target |
|---|---|
| First scan of 10,000 notes | No target. Report the number |
| Scan again with no change | Under 2 seconds |
| Scan again after a change of 10 notes | Under 1 second |
| Search, for each of the five query forms, median and 95th percentile of 50 runs | 95th percentile under 100 ms |
| List of a folder with 1,000 notes, each sort key | Under 50 ms |
| Read, parse and build the view model of a note of 5 MB | Report the number |
| Open a note of 5 MB in the editor, to the first paint | Report the number |

The program is not a test of the gate. Run it by hand on a release build.

If a number misses its target, find the cause with a profiler first. If the fix is small, do it
in this step. In the other case, write the cause and a proposal in the report.

Also measure these by hand, and write what you see:

- Scroll of the notes list with 1,000 rows, in each layout.
- Scroll of a long note in view mode.
- Typing in a note of 5 MB.

Write the numbers in a section "Measures" of `README.md`, with the date and the machine.

## Documents

- `README.md`: what the app does, where it keeps its data, the dependencies, and the build with
  OpenSSL from Homebrew.
- `CLAUDE.md`: the final section "Layout".
- Remove from `plans/` nothing. The plans stay as the record of version 1.

## List for the Android version

Write this list in the report, with what you learned. It is the input for the next plan.

- The CA certificates of libgit2. With OpenSSL on Android, a connection to GitHub fails with "the
  SSL certificate is invalid", also with `/system/etc/security/cacerts`. A PEM file of
  `QSslConfiguration::systemCaCertificates()`, given to `GIT_OPT_SET_SSL_CERT_LOCATIONS`, works.
  This was measured on the emulator on 2026-12-11.
- OpenSSL 3.1.8 of android_openssl is out of support. Before a release, build a 3.5 LTS with its
  `build_ssl.sh`, with the same library names.
- The ABIs other than arm64-v8a. The `android` preset builds arm64-v8a only.
- The Android backend of QtKeychain.
- The package name and the version of the APK. Today the package name is the placeholder of Qt,
  `org.qtproject.example.QtZettel`.
- The safe areas. The left drawer covers the status bar.
- Selection handles for touch in the editor.
- The editor toolbar above the on-screen keyboard.
- Sync in the background, with its conditions and notifications.
- The Back button on the main screen, and the permission requests.

## Report back

- The table of measures.
- The list of fixes from the review by eye.
- The list for the Android version.
- Each requirement of version 1 that is not met, with its ID.
