# Phase 9: SSH

## Goal

After this phase, a repository can sync with a Git remote over SSH. The app has a key manager and
a file of known hosts. These are steps 26 and 27 of the version 1 plan. Phase 7 built the sync
over HTTPS, and phase 8 the access to GitHub.

## Before you start

- Phases 0 to 7 are merged, and phase 8 is in review.
- The branch `phase-9-ssh` starts from the tip of phase 8, in the lane
  `.claude/worktrees/lane-b`. Before each step, run `git fetch origin`. If `origin/main` has new
  commits, merge it.
- Step 26 is hard: it adds the stored format `keys.json` and keeps private keys in the keychain.
  The phase runs on `nick-rules:coder`.
- Decisions that apply: D10, D12, D19, D20 and D21. The key manager generates ED25519 keys only.
  It imports ED25519, ECDSA and RSA keys.
- Mockups: the drawings "Git e GitHub" and "Dialoghi e stati" of the version 1 plan.
- The test `libgit2AcceptsAnSshKeyFromMemory` of phase 0 passes. Without it, SSH keys do not work.
- Phase 7 gives `GitRepository`, `RemoteUrl`, `SecretStore`, `GitCredentials`, `SyncService`,
  `SyncController` and `GitSetupForm.qml`. This phase adds SSH to each of them:
  - `RemoteUrl::Kind` is `Http` or `LocalPath`. `parse` refuses any user part in an HTTP(S) URL,
    and `http://` except for a loopback host. The SSH forms carry a user, and they keep it.
  - `GitTransfer{progress, cancel, login}` carries a `GitLogin{userName, password}`, and
    `GitCredentials` takes that login and answers each kind of credential once for each
    connection. It reads no secret itself.
  - `SyncService::loginOf` and `SyncController::loginFor` read the secret of a repository by its
    credential kind: `"none"`, `"password"` (`git/<id>/password`) and `"github"` of phase 8
    (`github/token`, through `gitHubLogin()`). A clone writes its secret only after it succeeds.
  - `GitSetupForm.qml` gives a setup map with the key `credential`, has `passwordField`,
    `clearSecret()` and `fillCommitter()`, and takes the required property `github`.
- Phase 8 adds the section "GitHub" of the settings page (`gitHubButton`), and the GitHub
  account page.

## Requirements

| ID | Requirement | Note for version 1 |
|---|---|---|
| GIT-02 | The Git setup must ask for the remote URL, in HTTPS form or in the SSH form `user@host:/path`. | This phase adds the SSH form |
| GIT-06 | For SSH, the user can pick a key from the key manager or paste a private key, with its passphrase. | |
| KEY-01 | The key manager must generate SSH key pairs. | ED25519 only |
| KEY-02 | The user can import existing SSH keys. | ED25519, ECDSA and RSA. No DSA (D21) |
| KEY-03 | A tap on a key must show its public key for copying. The private key must stay in the app. | |

## Design

| Type | Where | Role |
|---|---|---|
| `KeyManager` | `src/core/` | Generates, imports, lists and removes SSH keys |
| `KnownHosts` | `src/core/` | The host keys that the user accepted |
| `KeyListModel` | `src/app/` | The keys for QML |

`RemoteUrl` learns the kind `Ssh`, with the forms `ssh://user@host/path` and `user@host:/path`.
`GitLogin` gains the private key and its passphrase, and `GitCredentials` answers the SSH key
request of libgit2 with that key from memory. A new credential kind `"ssh"` names either a key of
the key manager, by its ID, or a pasted key, which the store keeps under the ID of the repository.

### Secrets

| Key | Content |
|---|---|
| `ssh/<key id>/private` | A private key |
| `ssh/<key id>/passphrase` | Its passphrase |

The rules of phase 7 for secrets apply: a secret is never in a file of the app, in the Git
configuration, in a URL or in the log.

### `KeyManager`

- Generate ED25519 keys with the `EVP_PKEY` functions of OpenSSL 3.
- The private key and the passphrase go to `SecretStore`. A file `<data>/keys.json` holds the
  rest: ID, name, type, public key and creation time.
- The public key shows in the one-line form of OpenSSH: type, key in Base64, name.
- Import accepts a pasted text or a file. The file picker is `Storage.pickFile` of StorageKit.
- Import accepts ED25519, ECDSA and RSA keys, in PEM and in the OpenSSH format.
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

### Interface

| File | Content |
|---|---|
| `GitSetupForm.qml` | For an SSH URL: a key of the key manager, or a pasted key with its passphrase, in place of the token field |
| `KeyManagerPage.qml` | The keys. Generate, import, show and copy the public key, remove. The known hosts |
| `HostKeyDialog.qml` | The host, the fingerprint, "Trust" and "Cancel" |

The settings page gets a row that opens the key manager page, beside `gitHubButton` of phase 8.

## Steps

### Step 26: `KeyManager`

This step is hard: it adds the stored format `keys.json` and keeps private keys in the keychain.

Tests in `tests/tst_keymanager.cpp`.

| Test | Bug that it catches |
|---|---|
| `knownPrivateKeyGivesItsKnownPublicKey` | The public key line is wrong, and a server refuses the key |
| `generatedKeyLoadsAgain` | A generated key is in a format that the import refuses |
| `pemImportWithAWrongPassphraseIsRefused` | A wrong passphrase is accepted, and the sync fails later |
| `privateKeyIsOnlyInTheSecretStore` | The private key is readable in `keys.json` |
| `removeOfAKeyInUseNamesItsRepositories` | A removed key breaks the sync of a repository with no warning |
| `publicKeyLineHasTypeKeyAndName` | The copied line lacks the name, or has line breaks |

For the first test, keep one private key and its public line as test data. Make the public line
once with `ssh-keygen -y`.

### Step 27: SSH transport and interface

Tests in `tests/tst_sshtransport.cpp` and `tests/tst_app.cpp`.

Some tests start a local `sshd` as the current user, on a free port of `127.0.0.1`. The test makes
a host key, an `authorized_keys` file and a configuration file in a temporary folder. If
`/usr/sbin/sshd` is missing, these tests skip.

| Test | Bug that it catches |
|---|---|
| `scpLikeUrlIsAnSshUrl` | `git@host:/path` is read as a local path |
| `cloneOverSshWorksForEachKeyType` | A key type that the app imports fails at the server |
| `wrongPassphraseFailsOnce` | A wrong passphrase makes libgit2 ask again with no end |
| `unknownHostAsksTheUser` | An unknown host is trusted with no question |
| `trustedHostIsNotAskedAgain` | The dialog shows at each sync |
| `changedHostKeyStopsTheSync` | The host has a new key, and the sync goes on |
| `setupFormFollowsTheUrlKind` | An SSH URL still shows the token field |
| `hostKeyDialogShowsTheFingerprint` | The dialog asks for trust and shows no fingerprint |

## Traps

- libssh2 with OpenSSL reads private keys from memory. Which formats it accepts for each key type
  is not measured. The test `cloneOverSshWorksForEachKeyType` measures it. If it refuses a format,
  change the format that `KeyManager` stores, and report it.
- OpenSSL does not read a key in the OpenSSH format with a passphrase. For such a key, the app
  can test the passphrase only at the first connection. Say so in the import dialog.
- The `sshd` tests need the Git tools on the `PATH` of the server process.
- libgit2 calls the credential callback again after each failure. An answer that never changes
  makes a loop.

## Out of scope

- Generation of ECDSA and RSA keys.
- DSA keys and PGP keys.
- An agent such as `ssh-agent`, and the SSH configuration of the user.

## Report back

- The declarations of `KeyManager` and `KnownHosts`.
- The key formats that libssh2 accepted for each key type.
- Each difference from this plan, with its reason.
- The surface that phase 10 uses: the new pages and dialogs, and their object names.
