# TODO

The progress of versions 1 and 2. Each phase has its plan in `plans/`, one branch and one pull request.
Each step is one commit on that branch, and that commit ticks the step here. The commit of the last
step also ticks the phase. `plans/README.md` says how a phase is built and what it needs before it
starts.

- [x] StorageKit (`plans/storagekit.md`)
  - [x] Part A: root checks, empty names, `NewOnly` and `File::handle()` (StorageKit `local-roots-and-save-file`)
  - [x] Part B: `file://` roots on Android (StorageKit `local-roots-and-save-file`)
  - [x] The submodule moves to the new commit (`bump-storagekit`)
- [x] Phase 0: foundations (`plans/phase-0-foundations.md`)
  - [x] Step 1: build and dependencies
  - [x] Step 2: adaptive shell
- [x] Phase 1: repositories and files (`plans/phase-1-repositories-and-files.md`)
  - [x] Step 3: `RepositoryRegistry`
  - [x] Step 4: `NoteStore`, names and dates
  - [x] Step 5: `RepositoryConfig`
  - [x] Step 6: `RecycleBin`
- [x] Intermediate: the Qt form of each feature (no plan file, branch `intermediate-qt-first`)
  - [x] Dates through `QDateTime::toString()`
  - [x] Excluded paths through `QRegularExpression::wildcardToRegularExpression()`
  - [x] `.qtzettel/config.json` through `QJsonDocument`
  - [x] Notes in UTF-16 and UTF-32
- [x] Phase 2: Markdown and index (`plans/phase-2-markdown-and-index.md`)
  - [x] Step 7: `MarkdownParser` and `Frontmatter`
  - [x] Step 8: `NoteMetadata`
  - [x] Step 9: `NoteIndex` and `LocalState`
  - [x] Step 10: `LinkResolver` and backlinks
  - [x] Step 11: `SearchQuery`
- [x] Phase 3: explorer and navigation (`plans/phase-3-explorer-and-navigation.md`)
  - [x] Step 12: the notes list
  - [x] Step 13: actions on the list
  - [x] Step 14: sidebar, repositories page and configuration page
- [x] Phase 4: viewer (`plans/phase-4-viewer.md`)
  - [x] Step 15: `MarkdownView`
  - [x] Step 16: interactions of the viewer
  - [x] Step 17: right panel and information dialog
- [x] Phase 5: editor (`plans/phase-5-editor.md`)
  - [x] Step 18: editor and save
  - [x] Step 19: coloring in edit mode
  - [x] Step 20: toolbar
  - [x] Step 21: triggers, pickers and links
- [x] Phase 6: search (`plans/phase-6-search.md`)
  - [x] Step 23a: one owner for the workspace of the models
  - [x] Step 23b: search interface
- [x] Phase 7: Git over HTTPS (`plans/phase-7-git.md`)
  - [x] Step 24: `GitRepository`
  - [x] Step 25: credentials and `SecretStore`
  - [x] Step 28: `SyncService`
  - [x] Step 29: sync interface
- [x] Phase 8: GitHub (`plans/phase-8-github.md`)
  - [x] Step 30: `GitHubClient`
  - [x] Step 31: GitHub interface
- [x] Phase 9: SSH (`plans/phase-9-ssh.md`)
  - [x] Step 26: `KeyManager`
  - [x] Step 27: SSH transport and interface
- [x] Phase 10: closing (`plans/phase-10-closing.md`)
  - [x] Step 31a: fixes of QtUiLib
  - [x] Step 32: small screens
  - [x] Step 33: measures

## Version 2

`plans/version-2-sessions.md` has the order of the phases and the lanes.

- [x] Phase 11: formats and index (`plans/phase-11-formats-and-index.md`)
  - [x] Step 34: formats
  - [x] Step 35: `FileStore`
  - [x] Step 36: index version 4
- [ ] Phase 12: Markdown module and shell (`plans/phase-12-markdown-module.md`)
  - [ ] Step 37: Markdown without QML
  - [ ] Step 38: `Workspace` without the note
  - [ ] Step 39: modules and shell
- [x] Phase 13: CSV data (`plans/phase-13-csv-data.md`)
  - [x] Step 40: reader and detector
  - [x] Step 41: table and writer
  - [x] Step 42: model
  - [x] Step 42a: merge in a sync
- [ ] Phase 14: lists, import and images (`plans/phase-14-lists-import-images.md`)
  - [ ] Step 43: each format in the lists
  - [ ] Step 44: import
  - [ ] Step 45: images
- [ ] Phase 15: CSV grid (`plans/phase-15-csv-grid.md`)
  - [ ] Step 46: grid and save
  - [ ] Step 47: format bar and errors
  - [ ] Step 48: commands
  - [ ] Step 48a: the table in the app
- [ ] Phase 16: PDF (`plans/phase-16-pdf.md`)
  - [ ] Step 49: document and page images
  - [ ] Step 50: the view
  - [ ] Step 51: find, panels and last position
  - [ ] Step 52: text in the search, and links to a page
- [ ] Phase 17: closing of version 2 (`plans/phase-17-closing-2.md`)
  - [ ] Step 53: small screens
  - [ ] Step 54: Android
  - [ ] Step 55: measures, licenses and documentation
  - [ ] Step 56: the list of the tests by hand of the owner, with a real GitHub account
