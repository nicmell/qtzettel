# Phase 7: Git over HTTPS

## Goal

After this phase, a repository can sync with a Git remote over HTTPS. The app keeps tokens in the
keychain and runs syncs from triggers. The interface for setup, status, log and reset works. These
are steps 24, 25, 28 and 29 of the version 1 plan. SSH is phase 9.

## Before you start

- Phases 0 to 5 are merged, and phase 6 is in review.
- The branch `phase-7-git` starts from the tip of phase 6, in the lane `.claude/worktrees/lane-b`.
  Before each step, run `git fetch origin`. If `origin/main` has new commits, merge it.
- Steps 24 and 28 are hard: a sync changes and removes files of the user, and `SyncService` runs
  work on threads. The phase runs on `nick-rules:coder`, as the owner decided for phases 7 to 10.
- Phase 5 gives the editor. Before any work that leaves or changes the open note,
  `Workspace::aboutToChangeNote` makes `EditorController` save, and each save names the
  repository of its note. After an outside change, a clean editor loads the note again, and a
  changed editor writes a conflict copy at its next save.
- Phase 6 gives `WorkspaceModel` in `workspacemodel.h`: the base of the list models of the
  workspace, with the `workspace` property, its reloads and a load number. A new list model of
  this phase derives from it. An open search closes on each change of folder or repository.
- Decisions that apply: D12, D13 and D19. D10, D20 and D21 apply to phase 9.
- Mockups: the drawings "Git e GitHub" and "Dialoghi e stati" of the version 1 plan.
- Tests of this phase use Git remotes in temporary folders. They need no network.

## Requirements

| ID | Requirement | Note for version 1 |
|---|---|---|
| SYNC-01 | Each repository can use one sync method. | Git is the only method |
| SYNC-03 | The user can turn on each of these sync triggers: a schedule, app start, note save and pull-to-refresh. | The schedule runs while the app is open |
| SYNC-04 | A button in the left drawer must start a sync by hand. | |
| SYNC-05 | The schedule intervals must be 5, 10, 15 and 30 minutes, and 1, 3, 6, 12 and 24 hours. | |
| SYNC-08 | Each repository can override the global sync configuration. | Not in version 1. Each repository has its own configuration, with no global layer |
| SYNC-10 | The app must log each sync action with its path, such as each download. The user can read the log. | |
| SYNC-11 | After a sync, the app must rescan the downloaded files in the background and update the notes list. | |
| SYNC-12 | A conflict rule must apply to all methods: automatic (the default), local side wins, or remote side wins. | Not in version 1. One rule: the local lines win |
| SYNC-17 | If a sync is about to delete most files of a repository, it must stop. | The guard of GIT-09. No sync-trash folder (Q-25) |
| GIT-01 | Git sync must work only for repositories in private storage. | All repositories of version 1 are private |
| GIT-02 | The Git setup must ask for the remote URL, in HTTPS form or in the SSH form `user@host:/path`. | HTTPS in this phase. Phase 9 adds SSH |
| GIT-03 | The setup must also ask for the branch, the committer name and email, the commit message, the user name, and a password or token. | |
| GIT-04 | If the user gives no branch, the app must use the default branch of the remote. | |
| GIT-05 | The commit message can contain date patterns. | `$$<pattern>$$`, as in phase 1 |
| GIT-07 | A Git sync must commit the local changes and rebase them on the remote changes. If the rebase fails, it must merge instead. Then it must push. | A sync merges. No rebase |
| GIT-08 | If a conflict cannot merge, the local side must win by default. The conflict rule can change this. | The local lines win. No rule to change it |
| GIT-09 | If the folder lacks more than half of the tracked files, and at least 10 of them, the sync must stop. It must not commit or push. | |
| GIT-10 | The user can edit `.gitignore`, list the commits of all branches, and reset the repository. | The reset only (Q-26) |
| GIT-11 | Git sync must trust the system CA certificates and the CA certificates that the user installed. | |
| REPO-01 | A new repository can be a Git clone. | |
| NAV-12 | If the user turned on that sync trigger, a pull on the list also starts a sync. | |
| NFR-01 | Note data must leave the device only through actions that the user sets up. | No sync before the user sets a remote |

## Design

| Type | Where | Role |
|---|---|---|
| `GitRepository` | `src/core/` | One Git repository through libgit2 |
| `RemoteUrl` | `src/core/` | Tells the kind of a remote URL: HTTPS or local path. Phase 9 adds SSH |
| `SecretStore` | `src/core/` | The interface for secrets, with one type on QtKeychain and one in memory for tests |
| `GitCredentials` | `src/core/` | Answers the credential requests of libgit2 for one operation |
| `SyncService` | `src/core/` | Runs and queues syncs, from triggers. Writes the log |
| `SyncController` | `src/app/` | The type for QML |

### `GitRepository`

Functions: init, clone, open, sync, the list of files that a reset changes, and reset.

Each handle of libgit2 lives in a type that frees it. Each long call takes a progress callback
and a cancel flag.

A sync does these steps:

1. Guard. Count the tracked files, and count the ones that are missing in the folder. If more
   than half are missing and 10 or more are missing, stop with the result "blocked". Make no
   commit.
2. Stage all changes, the removals too, with respect for `.gitignore`.
3. If the staged tree differs from the last commit, commit. The message comes from the pattern.
   The author is the committer of the configuration.
4. Fetch the remote.
5. If the remote branch does not exist, push and stop.
6. If the remote has new commits, merge the remote branch: a fast-forward when the local branch
   has no new commits, else a merge commit. Where both sides changed the same lines, the local
   lines win. The merge leaves no merge in progress.
7. Push.
8. If the remote refuses the push because it moved, go back to step 4. Do this 3 times at most.
9. Return the list of paths that changed in the folder, and the counts for the log.

Set these Git configuration values at init and at clone:

| Key | Value | Reason |
|---|---|---|
| `core.symlinks` | `false` | StorageKit follows links, so the app must not create them |
| `core.autocrlf` | `false` | The app keeps the line ending of each file |
| `core.filemode` | `false` | A change of file mode is not a change of a note |

At init and at clone, also write the line `.*.????????.tmp` to `.git/info/exclude`. The line
names the temporary files of `safeWrite()` of phase 1, such as `.Ideas.md.3f2a9c1e.tmp`. If a
save stops in a crash, its temporary file stays in the folder. Without the line, step 2 commits
it. The file `.git/info/exclude` stays on the device.

A clone with no branch uses the default branch of the remote. That is the behavior of libgit2.

### Symbolic links

The scan of phase 2 follows a link to a folder, so a link `loop -> .` makes it descend until
`ELOOP`, and two such links make it exponential. In this phase, the scan skips each symbolic
link. With `core.symlinks=false`, a link from the remote arrives as a plain file.

### Secrets and credentials

`SecretStore` has three functions: read, write and remove, each with a key. The results are
asynchronous.

| Key | Content |
|---|---|
| `git/<repository id>/password` | The password or token of an HTTPS remote |

- A secret is never in `repositories.json`, in `.qtzettel/config.json`, in the Git
  configuration, in a remote URL or in the log.
- The sync configuration of a repository is in `repositories.json`: remote URL, branch, user
  name, committer name and email, commit message, the kind of credential, the triggers and the
  interval. The default commit message is `Sync $$yyyy-MM-dd HH:mm$$`.
- `GitCredentials` gives one answer for each kind of credential in one operation. A second
  request for the same kind means that the first answer failed. Then it returns an error.
- QtKeychain jobs need an event loop. Read the secret on the main thread before the worker
  starts.
- A remove of a repository removes its secrets.

### `SyncService`

States of a repository: idle, queued, running, blocked and failed.

- One sync runs for a repository at a time. A request during a run queues one more run. More
  requests change nothing.
- Triggers: the button, the start of the app, a refresh of the list, a save, and the schedule.
- The save trigger waits 30 seconds after the last save. Then it starts one sync.
- The schedule is a timer for each repository, with one of the intervals of SYNC-05.
- Before a sync, `Workspace` emits `aboutToChangeNote`, so that the editor of that repository
  saves.
- After a sync, `Workspace` gives the changed paths to `NoteIndex`, and tells the open editor.
- A blocked repository does not sync again by itself. It waits for the user.
- The log is `<data>/logs/<id>.log`: one line for each action, with the time, the action and the
  path. At 1 MB the service starts a new file and keeps one old file.

### Interface

| File | Content |
|---|---|
| `GitSetupForm.qml` | Remote URL, branch, user name, password or token, committer name and email, commit message |
| `CloneDialog.qml` | The setup form, then the clone with progress and a cancel button |
| `SyncPage.qml` | Status, remote and branch, "Sync now" and "Open log". The trigger switches and the interval |
| `SyncLogPage.qml` | The lines of the log, newest first |
| `ResetDialog.qml` | The files that the reset changes, and a question before the reset |
| `SyncStoppedDialog.qml` | The counts of the guard, "Open log" and "Reset to remote" |

The sync button and the status line of the sidebar work from this phase. With no remote, the
button is disabled.

The form "New repository" gets the kind "Git clone". A private repository gets the action
"Connect to a Git remote", which runs init, sets the remote and starts the first sync.

## Steps

### Step 24: `GitRepository`

This step is hard: a sync and a reset change and remove files of the user.

Tests in `tests/tst_gitrepository.cpp`, and the scan test in the test file of the scan. Each test
of `GitRepository` makes a bare remote and two clones of it in a temporary folder. The two clones
act as two devices.

| Test | Bug that it catches |
|---|---|
| `changesOfBothDevicesArriveOnBoth` | A sync loses the commit of one device |
| `sameLineConflictTakesTheLocalLines` | Both devices change one line, and the remote line wins |
| `noMergeStaysInProgress` | After a merge with a conflict, the repository stays in the middle of a merge, and the next sync fails |
| `guardStopsFor12MissingFilesOf20` | The folder lost 12 of 20 tracked files, and the sync commits and pushes the removals |
| `guardLetsThrough6MissingFilesOf10` | The user deletes 6 notes of 10, and the sync stops, although fewer than 10 are missing |
| `guardLetsThroughHalfExactly` | 10 of 20 are missing, and the sync stops, although the rule says more than half |
| `refusedPushKeepsTheLocalCommit` | The remote moves between fetch and push, and the local commit is lost or never arrives |
| `cloneWithNoBranchUsesTheRemoteDefault` | The clone looks for a branch with a fixed name |
| `commitMessageHasTheDate` | The message holds `$$yyyy$$` as text |
| `noChangeMakesNoCommit` | Each sync adds an empty commit |
| `ignoredFilesStayLocal` | A file that `.gitignore` names goes to the remote |
| `temporaryFileOfASaveStaysLocal` | A temporary file that a crash during a save left in the folder goes to the remote |
| `cloneCreatesNoSymbolicLink` | A link in the remote becomes a link in the folder |
| `scanSkipsASymbolicLinkToAFolder` | A link `loop -> .` makes the scan descend until `ELOOP` |
| `resetGoesBackToTheRemoteState` | After a reset, local commits are still there |
| `syncReturnsTheChangedPaths` | The list of changed paths is empty after a pull |
| `cancelOfACloneLeavesNoFolder` | A cancelled clone leaves half a repository |

### Step 25: credentials and `SecretStore`

Tests in `tests/tst_gitcredentials.cpp`, with the store in memory.

| Test | Bug that it catches |
|---|---|
| `tokenIsInNoFileOfTheApp` | The token shows in `repositories.json`, in `.git/config` or in the log |
| `secondRequestOfOneKindFails` | A revoked token makes libgit2 ask again with no end |
| `removeOfARepositoryRemovesItsSecrets` | The token of a removed repository stays in the keychain |
| `urlWithAPasswordIsRefused` | The user pastes `https://user:token@host/...`, and the token goes into `.git/config` |

The test by hand with a real HTTPS remote and a token goes into the checklist of phase 8.

### Step 28: `SyncService`

This step is hard: it queues and runs syncs on threads, and saves the editor before a commit.

Tests in `tests/tst_syncservice.cpp`, with a clock and timers that the test controls.

| Test | Bug that it catches |
|---|---|
| `requestDuringARunQueuesOneRun` | A save during a sync starts a second sync on the same repository |
| `tenSavesStartOneSync` | Each auto-save starts a sync |
| `downloadedNoteUpdatesTheIndex` | After a pull, the list shows the old title |
| `changedEditorIsSavedBeforeTheCommit` | The text in the editor is not in the commit |
| `scheduleStartsASyncAtItsInterval` | The schedule never starts, or starts at the wrong interval |
| `blockedRepositoryWaitsForTheUser` | After the guard stops a sync, the schedule tries again and again |
| `logHasOneLineForEachChangedPath` | The log has one line for the whole sync |
| `quitDuringASyncStopsItCleanly` | A quit during a push leaves a lock file in `.git` |

### Step 29: sync interface

Tests in `tests/tst_app.cpp`.

| Test | Bug that it catches |
|---|---|
| `networkErrorEndsTheRunningState` | After an error, the status stays "running" |
| `failedCloneLeavesNoRepository` | A clone that fails leaves an entry in the list of repositories |
| `syncButtonIsDisabledWithNoRemote` | The button starts a sync with no remote and shows an error |
| `resetShowsItsFilesFirst` | A reset runs with no list and no question |
| `pullOnTheListStartsASyncWithItsTriggerOn` | With the refresh trigger on, a pull only refreshes |

## Traps

- libgit2 calls the credential callback again after each failure. An answer that never changes
  makes a loop.
- A refused push is not an error of `git_remote_push`. The refusal arrives in the callback
  `push_update_reference`. Read it.
- A merge needs a clean folder. Commit first.
- After `git_merge`, call `git_repository_state_cleanup`, or the repository keeps `MERGE_HEAD`.
- Do not set a certificate callback that accepts HTTPS certificates. SecureTransport tests
  each certificate with the trust of the system (GIT-11).
- A development build is not signed. The keychain can ask the user for access after each new
  build. Tests never use the real keychain.
- libgit2 must not look for the configuration of the user in tests. Point its search path at an
  empty folder, so that a `~/.gitconfig` cannot change a result.

## Out of scope

- SSH, the key manager and known hosts. Phase 9.
- A choice of conflict rule, a global sync configuration, the commit list and the editor of
  `.gitignore`.
- Dropbox, WebDAV and SFTP.
- Sync conditions and notifications of Android (SYNC-06, SYNC-07, SYNC-09).
- Launcher shortcuts for one-way sync.
- GitHub. Phase 8.

## Report back

- The declarations of the core types of this phase.
- The measured time of a sync with no change, and of a clone of the test repository.
- Each difference from this plan, with its reason.
- The surface that phases 8 and 9 use: the new public types and their properties, the object
  names, the configuration keys, and the credential kinds.
