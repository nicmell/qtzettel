# Phase 10: closing

## Goal

After this phase, each screen is correct at the width of a phone and in both color schemes. The
README gives the numbers of the measures for scan, search and large files. Two fixes of QtUiLib
land first. These are steps 32 and 33 of the version 1 plan, with one step before them.

## Before you start

- Phases 0 to 8 are merged, and phase 9 is in review.
- The branch `phase-10-closing` starts from the tip of phase 9, in the main checkout. Before each
  step, run `git fetch origin`. If `origin/main` has new commits, merge it.
- Decisions that apply: D16 and D17.
- Read the reports of phases 2, 4, 5, 6 and 7. They hold the first numbers. The reports of phases
  4 to 8 are the descriptions of pull requests #15 to #19 (`gh pr view <n>`). They name the object
  names of each screen.
- Phase 9 adds `KeyManagerPage.qml` (`keyManagerPage`, from `keyManagerButton` of the
  configuration page) and `HostKeyDialog.qml` (`hostKeyDialog`).

## Step 31a: fixes of QtUiLib

A change to QtUiLib lands in its own repository first, as `CLAUDE.md` says. Follow the rules in
the `CLAUDE.md` of QtUiLib:

1. In `external/qtuilib`, make a branch from its `origin/main`, write the tests and the fixes,
   run the checks of QtUiLib, and commit there.
2. Stop and report the branch and its commit. The lead pushes it, and opens and merges the pull
   request of QtUiLib.
3. When the lead resumes you, move the submodule to the merged commit, and run
   `npm ci --omit=dev` in `external/qtuilib` again. Commit the move as step 31a.

| Fix | Bug that its test catches |
|---|---|
| The label of `Toast` and the delegate of `ComboBox` set `textFormat: Text.PlainText` | A file name or a title with markup, such as `<b>x</b>`, shows as rich text |
| The fonts of Lato register before the first control exists | Qt warns "missing font family Lato" once for each process, because the first control measures the font before the `FontLoader`s of `ApplicationWindow` run |

After the move of the submodule, `tst_app` no longer needs to turn off the rule
`qt.qpa.fonts.warning`. Remove that line.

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
- Git setup, the sync page, the log, the key manager, the GitHub account page and the repository
  picker.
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
| Scan of a repository with one note of 200 MB, on the desktop and on the emulator | Report the number. The scan has no size limit for a note |
| A key in the editor in a note of 5 MB | Report the number. Phase 5 measured 16 ms in a Debug build |
| Build of the sidebar with 1,000 tags, and its rebuild after one `notesChanged` | Report the number |

The program is not a test of the gate. Run it by hand on a release build.

If a number misses its target, find the cause with a profiler first. If the fix is small, do it
in this step. In the other case, write the cause and a proposal in the report.

The sidebar builds every attribute row in a `Repeater`, and rebuilds all of them on each
`repositoryChanged` and `notesChanged`. Each step of the SpinBox of `Workspace::setBinExpiryDays`
emits `repositoryChanged`. If the rebuild with 1,000 tags is slow, this is the first cause to
look at.

The measures by hand of scroll and typing are not in version 1.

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
- The typed triggers with the composition of the input method. On the emulator, `[[` typed through
  Gboard with `adb shell input text` opened no picker (measured on 2026-12-12).
- The editor toolbar above the on-screen keyboard.
- Sync in the background, with its conditions and notifications.
- The Back button on the main screen, and the permission requests.
- `QCollator` has no ICU on Android, and bionic compares code points. A sort by title gives Adam,
  Zoe, Émile (measured on the emulator on 2026-12-12). `accentedTitleSortsWithItsLetter` has
  `QEXPECT_FAIL` on Android. Options: `java.text.Collator` through JNI, or a key of our own with
  no accents.
- The generation of ECDSA and RSA keys. Phase 9 generates ED25519 keys only.

## Report back

- The table of measures.
- The list of fixes from the review by eye.
- The list for the Android version.
- Each requirement of version 1 that is not met, with its ID.
- The known issues below, each with its state after this phase: fixed, measured, or open.

## Known issues from the reviews

The reviews of phases 4 to 9 left these for later. If a measure of step 33 points at one, fix it
in this phase. Else list it in the report.

- Each autosave emits `notesChanged`, which runs the search again and resets the search results
  and the notes list, so a list jumps to its top while the user types.
- A search that matches all notes with many matches in each note: `lorem` on 2,000 notes took
  1.05 s in a Debug build, in `snippet()`. If the measure of step 33 misses its target, compute
  snippets only for the rows that show.
- Each `TextBlock` row of the viewer makes a CheckBox and a marker Label, for tasks or not.
- `ViewerLink::kind` is a string with six fixed names. `roleNames()` builds a hash on each call.
  The app copies `plainTextOf` of the core. Test helpers are copied in four test programs.
- The repository is released between `resetPlan` and `reset`. A failed keychain write is ignored.
  A reset writes no log line. `copyTree` and the folder list follow folder links.
- A failed publish leaves the empty repository on GitHub, so a retry with the same name gets 422.
  The secondary limit of GitHub shows as a permission error. "Signed in" comes from the INI file,
  not from the keychain. `clone_url` is not checked against the host of the API.
