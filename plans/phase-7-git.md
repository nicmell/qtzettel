# Phase 7: Git

## Goal

After this phase, a repository can sync with a Git remote over HTTPS or SSH. The app keeps tokens
and keys in the keychain, has a key manager, and runs syncs from triggers. The interface for
setup, status, log, commits and reset works. These are steps 24 to 29 of the version 1 plan.

## Before you start

- Phases 0 to 5 are merged.
- Decisions that apply: D10, D12, D13, D19, D20 and D21.
- Mockups: the drawings "Git e GitHub" and "Dialoghi e stati" of the version 1 plan.
- The test `libgit2AcceptsAnSshKeyFromMemory` of phase 0 passes. Without it, SSH keys do not work.
- Tests of this phase use Git remotes in temporary folders. They need no network.

## Requirements

| ID | Requirement | Note for version 1 |
|---|---|---|
| SYNC-01 | Each repository can use one sync method. | Git is the only method |
| SYNC-03 | The user can turn on each of these sync triggers: a schedule, app start, note save and pull-to-refresh. | The schedule runs while the app is open |
| SYNC-04 | A button in the left drawer must start a sync by hand. | |
| SYNC-05 | The schedule intervals must be 5, 10, 15 and 30 minutes, and 1, 3, 6, 12 and 24 hours. | |
| SYNC-08 | Each repository can override the global sync configuration. | |
| SYNC-10 | The app must log each sync action with its path, such as each download. The user can read the log. | |
| SYNC-11 | After a sync, the app must rescan the downloaded files in the background and update the notes list. | |
| SYNC-12 | A conflict rule must apply to all methods: automatic (the default), local side wins, or remote side wins. | |
| SYNC-17 | If a sync is about to delete most files of a repository, it must stop. | The guard of GIT-09. No sync-trash folder (Q-25) |
| GIT-01 | Git sync must work only for repositories in private storage. | All repositories of version 1 are private |
| GIT-02 | The Git setup must ask for the remote URL, in HTTPS form or in the SSH form `user@host:/path`. | |
| GIT-03 | The setup must also ask for the branch, the committer name and email, the commit message, the user name, and a password or token. | |
| GIT-04 | If the user gives no branch, the app must use the default branch of the remote. | |
| GIT-05 | The commit message can contain date patterns. | `$$<pattern>$$`, as in phase 1 |
| GIT-06 | For SSH, the user can pick a key from the key manager or paste a private key, with its passphrase. | |
| GIT-07 | A Git sync must commit the local changes and rebase them on the remote changes. If the rebase fails, it must merge instead. Then it must push. | |
| GIT-08 | If a conflict cannot merge, the local side must win by default. The conflict rule can change this. | |
| GIT-09 | If the folder lacks more than half of the tracked files, and at least 10 of them, the sync must stop. It must not commit or push. | |
| GIT-10 | The user can edit `.gitignore`, list the commits of all branches, and reset the repository. | Reset: see Q-26 |
| GIT-11 | Git sync must trust the system CA certificates and the CA certificates that the user installed. | |
| KEY-01 | The key manager must generate SSH key pairs. | ED25519, ECDSA and RSA (D21) |
| KEY-02 | The user can import existing SSH keys. | |
| KEY-03 | A tap on a key must show its public key for copying. The private key must stay in the app. | |
| REPO-01 | A new repository can be a Git clone. | |
| NAV-12 | If the user turned on that sync trigger, a pull on the list also starts a sync. | |
| NFR-01 | Note data must leave the device only through actions that the user sets up. | No sync before the user sets a remote |

## Design

| Type | Where | Role |
|---|---|---|
| `GitRepository` | `src/core/` | One Git repository through libgit2 |
| `RemoteUrl` | `src/core/` | Tells the kind of a remote URL: HTTPS, SSH or local path |
| `SecretStore` | `src/core/` | The interface for secrets, with one type on QtKeychain and one in memory for tests |
| `GitCredentials` | `src/core/` | Answers the credential requests of libgit2 for one operation |
| `KeyManager` | `src/core/` | Generates, imports, lists and removes SSH keys |
| `KnownHosts` | `src/core/` | The host keys that the user accepted |
| `SyncService` | `src/core/` | Runs and queues syncs, from triggers. Writes the log |
| `SyncController`, `KeyListModel`, `CommitListModel` | `src/app/` | Types for QML |

### `GitRepository`

Functions: init, clone, open, sync, log of all branches, the list of files that a reset changes,
reset, and read and write of `.gitignore`.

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
6. If the remote has new commits, rebase the local commits on it. If the rebase has a conflict,
   abort the rebase and merge the remote branch instead. Resolve conflicts by the conflict rule.
7. Push.
8. If the remote refuses the push because it moved, go back to step 4. Do this 3 times at most.
9. Return the list of paths that changed in the folder, and the counts for the log.

Conflict rule:

| Rule | Lines that both sides changed | Other changes |
|---|---|---|
| Automatic | The local lines | Merged |
| Local wins | The whole local file | Merged |
| Remote wins | The whole remote file | Merged |

Set these Git configuration values at init and at clone:

| Key | Value | Reason |
|---|---|---|
| `core.symlinks` | `false` | StorageKit follows links, so the app must not create them |
| `core.autocrlf` | `false` | The app keeps the line ending of each file |
| `core.filemode` | `false` | A change of file mode is not a change of a note |

At init and at clone, also write the line `.*.????????.tmp` to `.git/info/exclude`. The line
names the temporary files of `SaveFile` of StorageKit, such as `.Ideas.md.3f2a9c1e.tmp`. If a
save stops in a crash, its temporary file stays in the folder. Without the line, step 2 commits
it. The file `.git/info/exclude` stays on the device.

A clone with no branch uses the default branch of the remote. That is the behavior of libgit2.

### Secrets and credentials

`SecretStore` has three functions: read, write and remove, each with a key. The results are
asynchronous.

| Key | Content |
|---|---|
| `git/<repository id>/password` | The password or token of an HTTPS remote |
| `ssh/<key id>/private` | A private key |
| `ssh/<key id>/passphrase` | Its passphrase |

- A secret is never in `repositories.json`, in `.qtzettel/config`, in the Git configuration, in a
  remote URL or in the log.
- The sync configuration of a repository is in `repositories.json`: remote URL, branch, user
  name, committer name and email, commit message, the kind of credential, the key ID, the
  triggers, the interval and the conflict rule. The default commit message is
  `Sync $$yyyy-MM-dd HH:mm$$`.
- `GitCredentials` gives one answer for each kind of credential in one operation. A second
  request for the same kind means that the first answer failed. Then it returns an error.
- QtKeychain jobs need an event loop. Read the secret on the main thread before the worker
  starts.
- A remove of a repository removes its secrets.

### `KeyManager`

- Key types: ED25519, ECDSA with the curve P-256, and RSA with 4096 bits.
- Generate keys with the `EVP_PKEY` functions of OpenSSL 3.
- The private key and the passphrase go to `SecretStore`. A file `<data>/keys.json` holds the
  rest: ID, name, type, public key and creation time.
- The public key shows in the one-line form of OpenSSH: type, key in Base64, name.
- Import accepts a pasted text or a file. The file picker is `Storage.pickFile` of StorageKit.
- Import accepts PEM keys and keys in the OpenSSH format.
- Before the remove of a key that a repository uses, the app asks again and names the
  repositories.

### `KnownHosts`

- The file is `<data>/known_hosts`, in the format of OpenSSH.
- The SSH certificate callback of libgit2 gives the host key. The answer comes from our file
  only. Do not use the `valid` value that libgit2 computes from the file of the user.
- A known key passes.
- For an unknown host, the worker waits and the interface asks the user. The dialog shows the
  fingerprint as `SHA256:` and Base64, as OpenSSH prints it. "Trust" adds the key.
- A different key for a known host stops the sync with its own result. The user can remove the
  old key on the key manager page only.

### `SyncService`

States of a repository: idle, queued, running, blocked and failed.

- One sync runs for a repository at a time. A request during a run queues one more run. More
  requests change nothing.
- Triggers: the button, the start of the app, a refresh of the list, a save, and the schedule.
- The save trigger waits 30 seconds after the last save. Then it starts one sync.
- The schedule is a timer for each repository, with one of the intervals of SYNC-05.
- Before a sync, `Workspace` saves each changed editor of that repository.
- After a sync, `Workspace` gives the changed paths to `NoteIndex`, and tells the open editors.
- A blocked repository does not sync again by itself. It waits for the user.
- The log is `<data>/logs/<id>.log`: one line for each action, with the time, the action and the
  path. At 1 MB the service starts a new file and keeps one old file.
- A global configuration has the triggers, the interval and the conflict rule. A repository can
  have its own values for each of them.

### Interface

| File | Content |
|---|---|
| `GitSetupForm.qml` | Remote URL, branch, user name, committer name and email, commit message. For HTTPS: password or token. For SSH: a key of the key manager, or a pasted key with its passphrase |
| `CloneDialog.qml` | The setup form, then the clone with progress and a cancel button |
| `SyncPage.qml` | Status, remote and branch, "Sync now" and "Open log". The trigger switches, the interval and the conflict rule. A choice between the global values and values of this repository |
| `SyncLogPage.qml` | The lines of the log, newest first |
| `CommitListPage.qml` | The commits of all branches: short ID, message, author, time, branch names |
| `KeyManagerPage.qml` | The keys. Generate, import, show and copy the public key, remove. The known hosts |
| `HostKeyDialog.qml` | The host, the fingerprint, "Trust" and "Cancel" |
| `ResetDialog.qml` | The files that the reset changes, and a question before the reset |
| `IgnoreFilePage.qml` | A plain text editor for `.gitignore` |
| `SyncStoppedDialog.qml` | The counts of the guard, "Open log" and "Reset to remote" |

The sync button and the status line of the sidebar work from this phase. With no remote, the
button is disabled.

The form "New repository" gets the kind "Git clone". A private repository gets the action
"Connect to a Git remote", which runs init, sets the remote and starts the first sync.

## Steps

### Step 24: `GitRepository`

Branch: `git-repository`. Tests in `tests/tst_gitrepository.cpp`. Each test makes a bare remote
and two clones of it in a temporary folder. The two clones act as two devices.

| Test | Bug that it catches |
|---|---|
| `changesOfBothDevicesArriveOnBoth` | A sync loses the commit of one device |
| `sameLineConflictTakesTheLocalLinesByDefault` | Both devices change one line, and the remote line wins |
| `remoteWinsRuleTakesTheRemoteFile` | The conflict rule has no effect |
| `failedRebaseFallsBackToAMerge` | A conflict in the rebase stops the sync with an error |
| `noRebaseStaysInProgress` | After a failed rebase, the repository stays in the middle of a rebase |
| `guardStopsFor12MissingFilesOf20` | The folder lost 12 of 20 tracked files, and the sync commits and pushes the removals |
| `guardLetsThrough6MissingFilesOf10` | The user deletes 6 notes of 10, and the sync stops, although fewer than 10 are missing |
| `guardLetsThroughHalfExactly` | 10 of 20 are missing, and the sync stops, although the rule says more than half |
| `refusedPushKeepsTheLocalCommit` | The remote moves between fetch and push, and the local commit is lost or never arrives |
| `cloneWithNoBranchUsesTheRemoteDefault` | The clone looks for a branch with a fixed name |
| `commitMessageHasTheDate` | The message holds `$$yyyy$$` as text |
| `noChangeMakesNoCommit` | Each sync adds an empty commit |
| `ignoredFilesStayLocal` | A file that `.gitignore` names goes to the remote |
| `temporaryFileOfASaveStaysLocal` | A temporary file that a crash of `SaveFile` left in the folder goes to the remote |
| `cloneCreatesNoSymbolicLink` | A link in the remote becomes a link in the folder |
| `resetGoesBackToTheRemoteState` | After a reset, local commits are still there |
| `syncReturnsTheChangedPaths` | The list of changed paths is empty after a pull |
| `cancelOfACloneLeavesNoFolder` | A cancelled clone leaves half a repository |

### Step 25: credentials and `SecretStore`

Branch: `git-credentials`. Tests in `tests/tst_gitcredentials.cpp`, with the store in memory.

| Test | Bug that it catches |
|---|---|
| `tokenIsInNoFileOfTheApp` | The token shows in `repositories.json`, in `.git/config` or in the log |
| `secondRequestOfOneKindFails` | A revoked token makes libgit2 ask again with no end |
| `removeOfARepositoryRemovesItsSecrets` | The token of a removed repository stays in the keychain |
| `urlWithAPasswordIsRefused` | The user pastes `https://user:token@host/...`, and the token goes into `.git/config` |

Do one test by hand: a sync with a real HTTPS remote and a token.

### Step 26: `KeyManager`

Branch: `key-manager`. Tests in `tests/tst_keymanager.cpp`.

| Test | Bug that it catches |
|---|---|
| `knownPrivateKeyGivesItsKnownPublicKey` | The public key line is wrong, and a server refuses the key |
| `eachGeneratedKeyLoadsAgain` | A generated key is in a format that the import refuses |
| `pemImportWithAWrongPassphraseIsRefused` | A wrong passphrase is accepted, and the sync fails later |
| `privateKeyIsOnlyInTheSecretStore` | The private key is readable in `keys.json` |
| `removeOfAKeyInUseNamesItsRepositories` | A removed key breaks the sync of a repository with no warning |
| `publicKeyLineHasTypeKeyAndName` | The copied line lacks the name, or has line breaks |

For the first test, keep one private key and its public line as test data. Make the public line
once with `ssh-keygen -y`.

### Step 27: SSH transport

Branch: `ssh-transport`. Tests in `tests/tst_sshtransport.cpp`.

Some tests start a local `sshd` as the current user, on a free port of `127.0.0.1`. The test makes
a host key, an `authorized_keys` file and a configuration file in a temporary folder. If
`/usr/sbin/sshd` is missing, these tests skip.

| Test | Bug that it catches |
|---|---|
| `scpLikeUrlIsAnSshUrl` | `git@host:/path` is read as a local path |
| `cloneOverSshWorksForEachKeyType` | A key type that the key manager makes fails at the server |
| `wrongPassphraseFailsOnce` | A wrong passphrase makes libgit2 ask again with no end |
| `unknownHostAsksTheUser` | An unknown host is trusted with no question |
| `trustedHostIsNotAskedAgain` | The dialog shows at each sync |
| `changedHostKeyStopsTheSync` | The host has a new key, and the sync goes on |

### Step 28: `SyncService`

Branch: `sync-service`. Tests in `tests/tst_syncservice.cpp`, with a clock and timers that the
test controls.

| Test | Bug that it catches |
|---|---|
| `requestDuringARunQueuesOneRun` | A save during a sync starts a second sync on the same repository |
| `tenSavesStartOneSync` | Each auto-save starts a sync |
| `downloadedNoteUpdatesTheIndex` | After a pull, the list shows the old title |
| `changedEditorIsSavedBeforeTheCommit` | The text in the editor is not in the commit |
| `scheduleStartsASyncAtItsInterval` | The schedule never starts, or starts at the wrong interval |
| `repositoryValuesWinOverTheGlobalValues` | A repository with its own interval uses the global one |
| `blockedRepositoryWaitsForTheUser` | After the guard stops a sync, the schedule tries again and again |
| `logHasOneLineForEachChangedPath` | The log has one line for the whole sync |
| `quitDuringASyncStopsItCleanly` | A quit during a push leaves a lock file in `.git` |

### Step 29: sync interface

Branch: `sync-interface`. Tests in `tests/tst_app.cpp`.

| Test | Bug that it catches |
|---|---|
| `networkErrorEndsTheRunningState` | After an error, the status stays "running" |
| `setupFormFollowsTheUrlKind` | An SSH URL still shows the token field |
| `failedCloneLeavesNoRepository` | A clone that fails leaves an entry in the list of repositories |
| `syncButtonIsDisabledWithNoRemote` | The button starts a sync with no remote and shows an error |
| `resetShowsItsFilesFirst` | A reset runs with no list and no question |
| `hostKeyDialogShowsTheFingerprint` | The dialog asks for trust and shows no fingerprint |
| `pullOnTheListStartsASyncWithItsTriggerOn` | With the refresh trigger on, a pull only refreshes |

## Traps

- libgit2 calls the credential callback again after each failure. An answer that never changes
  makes a loop.
- A refused push is not an error of `git_remote_push`. The refusal arrives in the callback
  `push_update_reference`. Read it.
- A rebase needs a clean folder. Commit first.
- Do not set a certificate callback that accepts HTTPS certificates. SecureTransport tests
  each certificate with the trust of the system (GIT-11).
- libssh2 with OpenSSL reads private keys from memory. Which formats it accepts for each key type
  is not measured. The test `cloneOverSshWorksForEachKeyType` measures it. If it refuses a format,
  change the format that `KeyManager` stores, and report it.
- OpenSSL does not read a key in the OpenSSH format with a passphrase. For such a key, the app
  can test the passphrase only at the first connection. Say so in the import dialog.
- A development build is not signed. The keychain can ask the user for access after each new
  build. Tests never use the real keychain.
- The `sshd` tests need the Git tools on the `PATH` of the server process.
- libgit2 must not look for the configuration of the user in tests. Point its search path at an
  empty folder, so that a `~/.gitconfig` cannot change a result.

## Out of scope

- Dropbox, WebDAV and SFTP.
- Sync conditions and notifications of Android (SYNC-06, SYNC-07, SYNC-09).
- Launcher shortcuts for one-way sync.
- DSA keys and PGP keys.
- GitHub. Phase 8.

## Report back

- The declarations of the core types of this phase.
- The key formats that libssh2 accepted for each key type.
- The measured time of a sync with no change, and of a clone of the test repository.
- Each difference from this plan, with its reason.
