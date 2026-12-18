# Plans

This folder holds one plan for each phase of QtZettel: phases 0 to 10 for version 1, which is complete,
and phases 11 to 17 for version 2. One more plan holds the changes to StorageKit. The
`nick-rules:coder` agent receives one plan and builds that phase.

For version 2, start with `version-2-sessions.md`. It has the order of the phases, the lanes, the
commands, the decisions that the lead takes alone, and its prompt.

## How a phase is built

Each phase is one branch and one pull request. The branch has the name of the plan file, such as
`phase-0-foundations`. A lead session of Claude Code runs the phase, and the coder agent builds it.

The lead session:

1. Makes sure that the plan agrees with the code and with the reports of the phases before it.
   The report of a phase is the description of its pull request.
2. Gives the plan to the owner for review. Then it gives the whole plan to the coder agent:
   `nick-rules:coder`. If a step changes threads, deletes or moves files of the user, or changes a
   stored format, the plan marks it as hard. Phase 5 ran on `nick-rules:coder-deep` for its hard
   step. The owner chose `nick-rules:coder` for phases 7 to 10, hard steps included. In version 2,
   each hard step runs on `nick-rules:coder-deep`, and the other steps on `nick-rules:coder`.
3. After the last step, reads the commits and the output of their checks, and starts the review
   agents on the branch. It gives the findings that hold to the coder agent. The coder fixes
   these findings in the phase:
   - A loss of data or a crash.
   - A wrong behavior that a user sees.
   - A broken rule of this file or of `CLAUDE.md`.
   - A test that cannot fail.

   The other findings go to the notes of the lead for later phases.
4. Opens the pull request with the report of the phase, and merges it into `main` with a merge
   commit.

The coder agent:

1. Reads `CLAUDE.md`, then this file, then the plan of the phase.
2. Does all the steps of the plan in order, in one run. Each step is one commit on the branch.
3. Writes the tests of a step before its code, as `nick-rules:coder` says. Each test in a plan
   names the bug that it catches.
4. Runs `cmake --workflow --preset gate` before each commit. The pre-push hook runs it too. It does
   not run `cmake --workflow --preset android`. When the lead pushes, the pre-push hook runs it.
5. Ticks the step in `TODO.md`, as its first lines say.
6. Fixes each finding of the review in a new commit.
7. At the end, writes the report that the section "Report back" of the plan asks for. The report
   ends with the surface that the next phase uses: the new public types and their properties, the
   object names, the configuration keys, and each place where the code left the plan.
8. In a pipeline, runs `git fetch origin` before each step and at the end of its run. If
   `origin/main` has commits that its branch lacks, it merges them first.

If a fact in a plan disagrees with the code, the code is right. Stop, and report the difference.

A plan copies the requirements that it needs. You do not need the specification to build a phase.

### Pipeline with the plan ahead

If two phases can overlap, they run as a pipeline. The coder of phase n works while phase n-1 is
in review and fix. The lead plans phase n+1 with the owner in that time too. Then the time of the
plan and of the review leaves the critical path. A phase that cannot overlap runs alone, as above.

Lanes hold the work. A lane is a checkout of the repository, with one phase in it:

- In version 1, an even phase worked in the main checkout, and an odd phase in the linked worktree
  `.claude/worktrees/lane-b`.
- In version 2, `version-2-sessions.md` gives the lane of each phase: the main checkout or
  `lane-b`.
- `git worktree add` makes a linked lane one time, and it stays. It needs
  `git submodule update --init` and a configure of its own. Git does not move a worktree with
  submodules.
- After a move of the QtUiLib submodule, each lane runs `npm ci --omit=dev` in `external/qtuilib`
  again.
- The coder of a linked lane starts without isolation, because an agent with `isolation: worktree`
  cannot enter the lane. Its brief puts `cd <lane> && ` before each Bash command, and gives Read,
  Edit and Write absolute lane paths. Its first command prints the folder, the branch and the tip.
- A linked lane is inside the repository. A recursive glob or search from the root that does not read
  `.gitignore` also finds its files. The only recursive glob of the build reads
  `src/app`, and `src/` from phase 12.

Branches, for a phase n that needs phase n-1:

- After the coder of n-1 reports done with the gate green, the branch of phase n starts from the
  tip of the branch of phase n-1.
- The fixes of phase n-1 are new commits on its own branch, by the coder that built it.
- Phase n gets those fixes only from `main`. After the pull request of n-1 merges, the coder of
  n merges `origin/main` before its next step.

A phase whose needs are merged starts from `main`. Phases that do not need each other run side by side,
and each one gets the work of the others from `main`.

Sync points:

1. Fork: the coder of n-1 reports done. The lead starts the reviews of n-1. It compares the copy
   of the plan of n, which the owner approved before, with the surface in the report of the coder
   of n-1. It corrects the copy where they differ. Then it makes the branch of n in the free lane,
   commits the copy there as the plan, and starts the coder of n.
2. Forward: the pull request of n-1 merges. The coder of n merges `origin/main` before its next
   step. No message is needed.
3. Join: the coder of n reports done with `main` merged. The reviews of n start.

Rules:

- In a chain of phases that need each other, at most two are not merged. The coder of n+1 starts only
  after the pull request of n-1 merges. The limit is for each chain. In version 2, phases 12 and 13 run
  side by side, and so do phases 15 and 16: `version-2-sessions.md` has the order and the largest number of
  coders.
- Each lane has one writer. The lead writes in a lane only while no agent works there.
- The lead reads a lane with `git -C <lane>` and absolute paths, or in a subshell,
  `(cd <lane> && …)`. A plain `cd <lane> && …` in a command of the lead moves the session of the
  lead into the lane.
- A plain `git status` writes the index under `index.lock`, and a commit of a coder at that
  moment fails. In a checkout where an agent works, the lead runs `git --no-optional-locks status`.
- After each coder run, the lead makes sure that no other lane has a change that is not of its own
  coder. Without isolation, nothing else stops a write there.
- A plan made ahead is a file outside plan mode, and the owner approves it in a chat message.
  Plan mode reaches the running agents too, and it forbids their edits. While a coder runs, the
  lead does not use plan mode.
- After the approval, the lead writes the changes into a copy of the plan file outside the
  repository. At the fork, the plan commit is that copy, so the coder of n starts sooner.
- If a finding changes the plan of n, the coder of n stops before its next step. The plan goes
  back to the owner.
- The lanes can compile at the same time. Before each compile, each coder looks at the free
  memory, as `CLAUDE.md` asks.
- The reviews of a phase read its lane. Give the lane path to the review agents and to the skills
  `qt-cpp-review` and `qt-qml-review`, which read the directory of the lead.
- During a run, Claude Code sends the lead the diagnostics of half-written lane files. The gate of
  the coder decides, not those diagnostics.
- At each event of the pipeline, the lead writes its time in the project memory: a coder starts or
  ends, a review, a round of fixes, a push, a merge.
- The owner takes the scope decisions of the remaining phases in one sitting. Then the lead writes
  the copies of their plans ahead, and the pipeline does not wait for the owner.
- In version 1, each lead session covered two phases. In version 2, one lead runs all the phases without the
  owner. Where this file says "the owner", "When the lead decides alone" in `version-2-sessions.md` applies.
  A memory file holds the state for a new session.
- The state of the pipeline is in git: `git worktree list`, the tips of the branches, `TODO.md`
  and `gh pr list`. After a compaction of its context, the lead reads the state from there.

The product follows a functional specification of a reference app. Work from these plans only. Do
not search for the reference app, its user guide or its release notes.

The specification is an example of what QtZettel does, not a contract. QtZettel needs no
compatibility with the reference app: not its formats, not its syntax, not its file layout. If Qt
has a feature, the plans take the Qt form of it. Each implementation stays as simple as it can.

## Sources

| Document | Where |
|---|---|
| Functional specification (English) | https://claude.ai/artifact/JdLmBoaFJUPoTyhLa6YcDe |
| Plan of version 1 with mockups and decisions (Italian) | https://claude.ai/artifact/V7xM33gD9ZNTLuTqzAqLUK |
| Plan of version 2 with mockups and decisions (Italian) | https://claude.ai/artifact/9SNy31i9LBvKkh4eYqJMoP |
| CSV files: the contract for the code | `csv/csv-in-qtzettel.md` |
| CSV files: the specification of Table Tool (Italian), which the contract adapts | `csv/TableTool - Specifica funzionale clean-room.md` |

The first three are private documents. The mockups of version 1 are in the second document, in seven
drawings. The mockups of version 2 are in the third document, in five drawings.

## Scope of version 1

Version 1 is a desktop app for macOS. Each screen must also work at the width of a phone, because
the Android version comes later.

Version 1 has three areas:

- Notes: the notes list, the editor, the viewer, Markdown, links, metadata and search.
- Repositories: collections of notes that the app keeps in its own data folder.
- Sync: Git over HTTPS and SSH, and access to GitHub with a personal access token.

These parts of the specification are not in version 1: note types, attachments, memo, revisions,
templates, saved searches, calendar, gallery, citations, encryption, app lock, backups, sharing,
themes, fonts, shortcut remapping, languages and plugins.

## Scope of version 2

Version 2 adds three formats next to the Markdown notes, and makes each format a module:

- CSV: a table that the user can edit, with the format of the file kept.
- PDF: read, find, select and copy. The search of a repository finds the text of PDF files.
- Images: view only.
- An import of files into a repository.
- Modules: one library and one QML module for each format. The shell names no format.

These are not in version 2: Git LFS, changes to PDF files, print, changes to images, formulas, sort and
filter in tables, other formats such as DOCX and XLSX, and files outside a repository.

## Decisions

| ID | Decision | Outcome |
|---|---|---|
| D1 | Files of private repositories | `NoteStore` uses `Dir` and `File` of StorageKit with a `file://` root in the app data folder. StorageKit changes first: see `storagekit.md` |
| D2 | Location on desktop | `AppDataLocation/repositories/<id>`. Each repository has the action "Show in Finder" |
| D3 | Markdown parser and viewer | md4c 0.6.0, and a viewer made of blocks: one `ListView` with one delegate for each block type |
| D4 | Frontmatter | Our parser, for flat maps of scalars and lists. The app changes one line of a key and never rewrites the block |
| D5 | Index and search | SQLite FTS5 through Qt Sql. One database for each repository, which the app can rebuild from the files |
| D6 | Formulas | Not rendered. The viewer shows the source of a formula in a box |
| D7 | Code coloring | Not in version 1. Code blocks use a monospace font with no colors |
| D8 | Maps | Not in version 1. A map image does not load, so the viewer shows its alt text |
| D9 | Emoji aliases and read aloud | Not in version 1 |
| D10 | SSH | In version 1, with libssh2 and OpenSSL. A key manager for SSH keys. Phase 9, after the sync over HTTPS and GitHub |
| D11 | GitHub access | A personal access token only. No OAuth flow |
| D12 | Secrets | QtKeychain 0.18.0 as a submodule |
| D13 | libgit2 | Tag v1.9.7, static, no tests, no CLI, HTTPS through SecureTransport on macOS and through OpenSSL on Android |
| D14 | Recycle bin | In version 1: move, list, restore, expiry after 7 days. It lives outside the Git tree |
| D15 | Scope limits | In: text snippets. Out: saved searches, templates, shortcut remapping, a folder tree in the sidebar |
| D16 | Layout | Three width classes: under 600 px, 600 to 899 px, 900 px and more. The right panel is fixed from 1200 px. `ControlSize.Touch` only on Android |
| D17 | Fonts and icons | Lato for text and Phosphor regular icons, as in QtUiLib. The monospace font is not decided: use the system font behind one function |
| D18 | Configuration folder | `.qtzettel` in the repository root, with the JSON file `config.json`. The app does not read the folder of the reference app |
| D19 | OpenSSL | OpenSSL 3 from Homebrew on macOS, found with `find_package(OpenSSL)`. On Android, the OpenSSL 3 of android_openssl of KDAB in the SDK: Qt Network loads the same libraries. The project builds no OpenSSL |
| D20 | SSH host keys | A `known_hosts` file of the app. The app asks the user at the first connection. A changed key stops the sync |
| D21 | Key types | ED25519, ECDSA and RSA. No DSA. The key manager generates ED25519 keys only |

Decisions of version 2. The owner accepted D22 to D40 on 2026-12-16, and approved the plans.

| ID | Decision | Outcome |
|---|---|---|
| D22 | Form of the modules | Static libraries. The app registers each format in one place. CMake stops if a format links another format or the shell |
| D23 | Between shell and formats | The shell loads the view of a format by its URL, from a registry. The module `QtZettel.Base` holds `Workspace` and the common controls |
| D24 | Which files are documents | Each file of a registered format: in the list, the recent list, the search and the links. The switch "Other files" is for the rest |
| D25 | Pin and bookmark | For notes only, where they are in the frontmatter |
| D26 | Names in the code | `note` becomes `document` in common code, in commits of their own. The user still reads "note" for Markdown |
| D27 | Order | The split first (phases 11 and 12), then the formats |
| D28 | Point 3 of the request | It does not exist. The numbers skip it |
| D29 | CSV reader | Our own. The detection needs the errors of the reader, and csv-parser reports none |
| D30 | Numbers in a CSV file | The text of a cell stays as in the file. The number sets the alignment and the decimal change of "Convert…" |
| D31 | Save of a CSV file | Automatic. An untouched row keeps its bytes |
| D32 | Encodings of a CSV file | UTF-8, UTF-16 and UTF-32 with their byte order mark, ISO-8859-1, and Windows-1252 with a table of our own |
| D33 | Files into a repository | "Import files…" and a drop on the list. Never over a file that exists. A question over 100 MiB |
| D34 | Image formats | The Qt component "Qt Image Formats" for macOS and Android. HEIC on macOS only |
| D35 | Scope of CSV | In: titles that the user can rename, a format bar that is always active, commands for rows and columns, "Convert…". Out: sort, filter, formulas, drag to other apps, a toolbar that the user configures |
| D36 | PDF engine | Qt PDF, with the view logic of `qpdf-reader`. No Poppler: its license would cover the app |
| D37 | Highlights and notes in a PDF | Not written. The ones in the file show |
| D38 | Text of PDF files in the search | In, in a second pass after the scan |
| D39 | Scope of images | View only |
| D40 | Merge in a sync | CSV files merge by rows. If two changes do not fit together, both files stay: the remote one is a conflict copy. The same for an image or a PDF that both devices changed or added. Notes merge by lines, as before |

## Architecture

The code has four layers. Each layer calls only the layer below it.

| Layer | Target | Content |
|---|---|---|
| Interface | `qtzettel_ui`, QML module `QtZettel` | QML files that use QtUiLib components |
| Models for QML | `qtzettel_ui` | C++ types that QML creates: list models and controllers |
| Core | `qtzettel_core` | C++ with no QML: files, parser, index, Git, GitHub, secrets |
| Data | none | The repository folder, the local data of the app, the Git remote |

From phase 12, the interface and the models split into a shell, a base and one module for each format:

| Target | Folder | QML module | Can link |
|---|---|---|---|
| `qtzettel_core` | `src/core/` | none | No other target of the project |
| `qtzettel_base` | `src/base/` | `QtZettel.Base` | The core |
| `qtzettel_<format>` | `src/formats/<format>/` | `QtZettel.Markdown`, `.Csv`, `.Pdf`, `.Images` | The core and the base. Never another format or the shell |
| `qtzettel_ui` | `src/shell/` | `QtZettel` | The core and the base. Never a format |
| `qtzettel_formats`, `QtZettel` | `src/app/` | none | All of them |

Rules:

- A QML file never opens a file, a database or libgit2.
- `qtzettel_core` does not link Qt Quick. Its tests run with no window.
- Slow work runs on worker threads: scans, index queries, file work and Git. The core gives the
  result back on the thread of the caller.
- Each thread that uses SQLite has its own connection.
- One Git repository works on one thread at a time.

### Folders

| Path | Content |
|---|---|
| `src/core/` | The target `qtzettel_core` (phase 0 creates it) |
| `src/app/` | `main.cpp`, the QML files and the C++ models for QML. From phase 12, `main.cpp` and the list of formats only |
| `src/base/`, `src/shell/`, `src/formats/` | The targets of the table above (phase 12 creates them, phase 13 adds the first new format) |
| `tests/` | One test program for each unit: `tst_<unit>.cpp` |
| `external/` | The submodules |

### Data of the app

`<data>` is `QStandardPaths::AppDataLocation`. On macOS that is
`~/Library/Application Support/QtZettel`.

| Path | Content | Can the app rebuild it? |
|---|---|---|
| `<data>/repositories/<id>/` | The note files, `.qtzettel/config.json`, `.git/` | No. It is the source of truth |
| `<data>/repositories.json` | The list of repositories with their local properties | No |
| `<data>/index/<id>.sqlite` | The index of a repository | Yes, from the files |
| `<data>/state/<id>.sqlite` | Open counts, recent notes, history, cursor positions | No. It stays on the device |
| `<data>/trash/<id>/` | The recycle bin of a repository | No |
| `<data>/keys.json` | The SSH keys: names, types and public keys. Private keys are in the keychain | No |
| `<data>/.ssh/known_hosts` | SSH host keys that the user accepted. libgit2 reads it, with `<data>` as its home | No |
| `<data>/logs/<id>.log` | The sync log of a repository | No |

Tests never use `<data>`. Each core type takes its base folder as a parameter, and a test passes a
temporary folder.

### Libraries

| Library | Version | Folder | Use | License |
|---|---|---|---|---|
| QtUiLib | pinned commit | `external/qtuilib` | Controls style, components and the Lato font | BSD-3-Clause. Lato: SIL Open Font License |
| StorageKit | pinned commit | `external/storagekit` | File access | No license file |
| libgit2 | v1.9.7 | `external/libgit2` | Git | GPL-2.0 with linking exception |
| libssh2 | libssh2-1.11.1 | `external/libssh2` | SSH transport of libgit2 | BSD-3-Clause |
| md4c | v0.6.0 | `external/md4c` | Markdown parser | MIT |
| QtKeychain | 0.18.0 | `external/qtkeychain` | Tokens, private keys, passphrases | BSD-3-Clause |
| OpenSSL | 3.x from Homebrew. On Android, 3.1.8 of android_openssl | installed | Crypto of libssh2, HTTPS of libgit2 on Android, key generation | Apache-2.0 |
| Qt PDF | 6.12.0, with the Qt install | installed | PDF files, from phase 16 | LGPL-3.0-only. PDFium: BSD-3-Clause, with Abseil (Apache-2.0), FreeType, ICU, libjpeg-turbo, libpng, zlib and fast_float. SBOM: `qtpdf-6.140.0.spdx.json` and `qtwebengine-chromium-pdf-6.140.0.spdx.json` |
| Qt Image Formats | 6.12.0, with the Qt install | installed | WebP, TIFF and HEIC, from phase 14 | LGPL-3.0-only, with libwebp (BSD-3-Clause) and libtiff (libtiff license). SBOM: `qtimageformats-6.12.0.spdx.json` |
| qpdf-reader | the logic of four QML files | `src/formats/pdf/` | The view of a PDF file, from phase 16 | GPL-2.0-or-later. Its one author is the owner, who allowed the use on 2026-12-16 |
| Phosphor icons | the version in the lock file of QtUiLib | `external/qtuilib/node_modules`, through `qtuilib_phosphor_icons()` | Icons | MIT |

Never add a library version that is less than 7 days old.

## Conventions

- Each target of the project calls `qtzettel_checks`. The submodules do not.
- A change to QtUiLib or StorageKit lands in its own repository first. Then the submodule moves.
- Text that the user sees is English in the code, inside `qsTr()`.
- A commit subject has the form `type: sentence`, as in the history of this repository.
- If the tests of a step pass and the gate passes, the step is complete.
- A core type that needs the time, a folder or a secret store takes it as a parameter. Tests pass
  their own.
- Time each compile with `/usr/bin/time -l`, and keep the wall time and the maximum RSS in the
  project memory.

### Text

- A `QChar` is one UTF-16 unit. A character above U+FFFF, such as an emoji, takes two of them.
  Walk text by code point with `QChar::isHighSurrogate()` and `QChar::surrogateToUcs4()`.
  `QString::toUcs4()` gives all the code points of a text at once. `QStringIterator` is private in
  Qt 6.12 (`qstringiterator_p.h`). Walk text by grapheme with `QTextBoundaryFinder`. If a walk
  looks only for characters up to U+FFFF, it can go by `QChar`.
- Compare names, titles and tags with `comparisonKey()` of `src/core/textkey.h`: Unicode form C,
  with letter case folded. Put form C into the search index too. Never change the form of the
  text of a file.
- Sort text that the user sees with `QCollator`.
- In QML, a `Text` that shows a file name or a text of the user sets `textFormat: Text.PlainText`.
- Emoji are text like any other character. The app has no emoji picker: the picker of the system
  inserts them.

### Touch and desktop

The specification describes touch gestures. On desktop, each gesture has a second way:

| Gesture in a requirement | Desktop |
|---|---|
| Long-press | Right-click opens the same menu or does the same action |
| Swipe that opens a drawer | A button opens it. At 900 px and more the sidebar is a fixed column |
| Pull to refresh | A refresh button, and the standard refresh key |
| Double tap | Double click |

The touch gestures stay active on desktop, for the Android version.

### Width classes

| Width | Sidebar | Notes list | Note | Right panel |
|---|---|---|---|---|
| Under 600 px | `Drawer` from the left | Full page | Full page over the list | `Drawer` from the right |
| 600 to 899 px | `Drawer` from the left | Fixed column | Column beside the list | `Drawer` from the right |
| 900 px and more | Fixed column of 232 px | Fixed column | Column beside the list | `Drawer` from the right. Fixed column from 1200 px |

## Phases

| Plan | Steps of the version 1 plan | Needs |
|---|---|---|
| `storagekit.md` part A | none | nothing |
| `phase-0-foundations.md` | 1, 2 | nothing |
| `phase-1-repositories-and-files.md` | 3 to 6 | phase 0, and `storagekit.md` part A merged |
| `phase-2-markdown-and-index.md` | 7 to 11 | phase 1 |
| `phase-3-explorer-and-navigation.md` | 12 to 14 | phase 2 |
| `phase-4-viewer.md` | 15 to 17 | phase 3 |
| `phase-5-editor.md` | 18 to 21 | phase 4 |
| `phase-6-search.md` | 23a, 23b | phase 3. It can run before phase 4 |
| `phase-7-git.md` | 24, 25, 28, 29 | phase 5 |
| `phase-8-github.md` | 30, 31 | phase 7 |
| `phase-9-ssh.md` | 26, 27 | phase 8 |
| `phase-10-closing.md` | 31a, 32, 33 | all phases |
| `storagekit.md` part B | none | Before the Android version, not before version 1 |

Version 2. `version-2-sessions.md` says which phases run side by side.

| Plan | Steps of the version 2 plan | Needs |
|---|---|---|
| `phase-11-formats-and-index.md` | 34 to 36 | version 1 |
| `phase-12-markdown-module.md` | 37 to 39 | phase 11 |
| `phase-13-csv-data.md` | 40 to 42a | phase 11. `csv/csv-in-qtzettel.md` is its contract |
| `phase-14-lists-import-images.md` | 43 to 45 | phases 12 and 13 |
| `phase-15-csv-grid.md` | 46 to 48 | phase 14 |
| `phase-16-pdf.md` | 49 to 52 | phase 14 |
| `phase-17-closing-2.md` | 53 to 56 | all phases. Step 56 writes the list of the tests by hand of the owner |

The types and functions in a plan are a starting design. The phase that builds a type decides its
final form and reports it.

## Defaults for open questions

The specification leaves these points open. Use the default until the analyst answers.

| ID | Question | Default |
|---|---|---|
| Q-01 | Character that replaces a forbidden character in a file name | `_` |
| Q-02 | How the date and the title make the name of a new note | Date, one space, title: `20260305 Budget.md` |
| Q-03 | A date in the file name and a `date` key together | The `date` key wins |
| Q-04 | A `date` value of 6 to 13 digits | A prefix of `yyyyMMddHHmmss`. Ignore an odd last digit |
| Q-05 | Two notes with the same name in different folders | First the folder of the note that holds the link, then the shortest path |
| Q-06 | A tap on a link to a note that does not exist | The app offers to create the note |
| Q-07 | After an extract, a link replaces the selected text | Yes, in the link format that the user chose |
| Q-08 | A rename of a note updates the links to it | No. Before the rename, the app says how many notes link to the note |
| Q-09 | What focus mode changes | It hides the bars, the sidebar and the panels. The text stays in a centered column |
| Q-10 | Toolbar actions for text configuration, icons and sync tags | Not built until the analyst answers |
| Q-11 | Markup of the underline action | `<u>text</u>` |
| Q-12 | Languages with code coloring | None: code coloring is not in version 1 |
| Q-14 | Difference between pin, bookmark and star | Pin: top of the list, key `pin: true`. Bookmark: key `bookmark: true` and a section in the sidebar. Star reads as bookmark |
| Q-15 | Filter chips of search | Current folder, and the tags that the results hold |
| Q-16 | Tags tab of the right panel | The tags of the open note |
| Q-17 | Word order in a search | Free |
| Q-18 | Choices of the add-note button | Ask for the title, or create a fleeting note at once |
| Q-21 | Where snippets live | In the app data folder. Sync does not carry them |
| Q-25 | Sync-trash folder | None. With Git, deleted files stay in the history. The guard of GIT-09 applies |
| Q-26 | Reset of a Git repository | After the user agrees, the local branch goes back to the state of the remote branch. The app lists the files that change first |
| Q-28 | Default pause of auto-save | 2 seconds |
| Q-32 | Default trigger aliases | Only the ones in the table of EDIT-15 |
| Q-34 | `${key}$` with a list value | The values, joined with a comma and a space |
| Q-35 | Org files | Not in version 1. A `.org` file is not a note |
| Q-36 | File encoding | UTF-8, or UTF-16 and UTF-32 with a byte order mark. A save keeps the encoding. If its encoding does not give back the bytes of a file, such as a file that is not valid UTF-8, the file opens read-only |
| Q-39 | Open counts, recent notes, history | They stay on the device |
| Q-40 | Reverse order of the list | Yes, with a command that reverses the order |
| TB-04 | The 11 Markdown buttons, which the specification does not list | Bold, italic, strikethrough, highlight, inline code, code block, superscript, subscript, underline, spoiler, comment |
| REPO-17 | `*` in `excluded_paths` and the `/` character | `*` also matches `/`, because the rule says any run of characters |
