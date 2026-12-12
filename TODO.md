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
- [ ] Phase 2: Markdown and index (`plans/phase-2-markdown-and-index.md`)
  - [x] Step 7: `MarkdownParser` and `Frontmatter`
  - [ ] Step 8: `NoteMetadata`
  - [ ] Step 9: `NoteIndex` and `LocalState`
  - [ ] Step 10: `LinkResolver` and backlinks
  - [ ] Step 11: `SearchQuery`
- [ ] Phase 3: explorer and navigation (`plans/phase-3-explorer-and-navigation.md`)
  - [ ] Step 12: the notes list
  - [ ] Step 13: actions on the list
  - [ ] Step 14: sidebar, repositories page and configuration page
- [ ] Phase 4: viewer (`plans/phase-4-viewer.md`)
  - [ ] Step 15: `MarkdownView`
  - [ ] Step 16: interactions of the viewer
  - [ ] Step 17: right panel and information dialog
- [ ] Phase 5: editor (`plans/phase-5-editor.md`)
  - [ ] Step 18: editor and save
  - [ ] Step 19: coloring in edit mode
  - [ ] Step 20: toolbar
  - [ ] Step 21: triggers, pickers and links
  - [ ] Step 22: second window
- [ ] Phase 6: search (`plans/phase-6-search.md`)
  - [ ] Step 23: search interface
- [ ] Phase 7: Git (`plans/phase-7-git.md`)
  - [ ] Step 24: `GitRepository`
  - [ ] Step 25: credentials and `SecretStore`
  - [ ] Step 26: `KeyManager`
  - [ ] Step 27: SSH transport
  - [ ] Step 28: `SyncService`
  - [ ] Step 29: sync interface
- [ ] Phase 8: GitHub (`plans/phase-8-github.md`)
  - [ ] Step 30: `GitHubClient`
  - [ ] Step 31: GitHub interface
- [ ] Phase 9: closing (`plans/phase-9-closing.md`)
  - [ ] Step 32: small screens
  - [ ] Step 33: measures
