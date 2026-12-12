# TODO

The progress of version 1. Each phase has its plan in `plans/`, one branch and one pull request.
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
- [ ] Phase 9: SSH (`plans/phase-9-ssh.md`)
  - [ ] Step 26: `KeyManager`
  - [ ] Step 27: SSH transport and interface
- [ ] Phase 10: closing (`plans/phase-10-closing.md`)
  - [ ] Step 31a: fixes of QtUiLib
  - [ ] Step 32: small screens
  - [ ] Step 33: measures
