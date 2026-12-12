# Phase 8: GitHub

## Goal

After this phase, the user can give the app a personal access token of GitHub. The app then lists
the repositories of the account, clones one, and publishes a local repository to a new private
repository on GitHub. These are steps 30 and 31 of the version 1 plan.

## Before you start

- Phases 0 to 6 are merged, and phase 7 is in review.
- The branch `phase-8-github` starts from the tip of phase 7, in the main checkout. Before each
  step, run `git fetch origin`. If `origin/main` has new commits, merge it.
- Phase 7 syncs over HTTPS only. SSH comes in phase 9, after this phase.
- Phase 7 gives these:
  - `GitRepository` (`gitrepository.h`) with `GitRemote{url, branch}`, `GitLogin{userName,
    password}` and `GitTransfer{progress, cancel, login}`. `RemoteUrl` accepts `https://`,
    `http://` (for local test servers) and local paths.
  - `SecretStore` (`secretstore.h`), with one type on QtKeychain and one in memory for tests.
    `GitCredentials` answers each kind of credential once for each connection.
  - The sync configuration of a repository in `repositories.json`: `sync: {remoteUrl, branch,
    userName, credential, committerName, committerEmail, commitMessage, triggers, intervalMinutes}`.
    The credential kinds are `"none"` and `"password"`, with the secret `git/<id>/password`.
  - `SyncService` and `SyncController`. `main.cpp` makes the controller, and `Main.qml` gets it as
    the required property `sync`. QML calls the sync actions through a `SyncActions` element.
  - `Workspace::addRepository` and `removeRepository`. A failed clone removes its secrets.
  - `GitSetupForm.qml`, `CloneDialog.qml` (`cloneDialog`, `cloneProgress`), `SyncPage.qml`
    (`syncPage`, `connectButton`), and the kind `repositoryKind` of `RepositoryForm.qml`.
- Decision that applies: D11. The app uses a personal access token only. It has no OAuth flow.
- Mockup: the drawing "Git e GitHub" of the version 1 plan, panels "GitHub account" and "Choose a
  repository".
- Read the current GitHub REST documentation for the three calls below. Take the request headers
  and the API version from it, not from memory.

## Requirements

The specification has no requirement for GitHub. It asks for a user name and a password or token
for a Git remote over HTTPS (GIT-03). This phase adds what the owner asked for:

| ID | Requirement |
|---|---|
| GH-01 | The user can give one personal access token. The app keeps it in the keychain. |
| GH-02 | The app shows the account of the token. The user can sign out, which removes the token. |
| GH-03 | The app lists all repositories that the token can reach, with their visibility. |
| GH-04 | The user can clone a listed repository as a new QtZettel repository. |
| GH-05 | The user can publish a private QtZettel repository to a new private repository on GitHub. |
| GH-06 | A repository from GitHub syncs with the token of the account. The user does not type it again. |

The IDs `GH-01` to `GH-06` are names of this plan. They are not in the specification.

## Design

| Type | Where | Role |
|---|---|---|
| `GitHubClient` | `src/core/` | Three calls of the GitHub REST API |
| `GitHubController` | `src/app/` | The state of the account for QML, and the clone and publish flows |
| `GitHubRepositoryModel` | `src/app/` | The listed repositories, with a filter |

### `GitHubClient`

The client takes its base URL and its network manager as parameters. The default base URL is
`https://api.github.com`. Tests pass the URL of a local server.

| Function | Call | Result |
|---|---|---|
| Account | `GET /user` | Login, name and email |
| Repositories | `GET /user/repos`, 100 for each page | All pages. The client follows the `Link` header with `rel="next"` |
| Create | `POST /user/repos` with a name and `private: true` | Full name, clone URL and default branch |

- Each request has the token in the `Authorization` header and the user agent `QtZettel`.
- The client never puts the token in a URL and never writes a header to the log.
- The client does not follow a redirect to another host.

| Answer | Message for the user |
|---|---|
| 401 | GitHub refused the token |
| 403 with no requests left | The request limit is reached. Show the reset time |
| 403 or 404 for a create | The token cannot create repositories |
| 422 for a create | A repository with this name exists |
| No network | GitHub is not reachable |

### Token and credentials

- The token lives in `SecretStore` under the key `github/token`.
- Login, name and email are not secrets. Keep them in `AppConfiguration`.
- A repository that comes from GitHub has the new credential kind `"github"` in its sync
  configuration, beside `"none"` and `"password"` of phase 7. `GitCredentials` then reads
  `github/token`, with the login as the user name.
- A sign-out removes the token. Repositories of the kind `"github"` then fail their sync with a
  message that asks for a new token.
- `GitSetupForm.qml` of phase 7 fills the committer name and email from the account, as a first
  value that the user can change.

### Interface

| File | Content |
|---|---|
| `GitHubAccountPage.qml` | Step 1: a button that opens the token page of GitHub in the browser. Step 2: a field for the token and the button "Sign in". One line says which access the token needs. After a sign-in: the login and the button "Sign out" |
| `GitHubRepositoryPicker.qml` | A filter field, the repositories with "Private" or "Public", a row "New private repository on GitHub", and the buttons "Cancel" and "Clone" |
| `PublishDialog.qml` | The name of the new repository on GitHub, and the button "Publish" |

Entries:

- The sidebar entry `Settings` gets a section "GitHub" that opens the account page.
- In the form "New repository", the kind "Git clone" (`repositoryKind`) gets the button "Choose
  from GitHub".
- A private repository with no remote gets the action "Publish to GitHub" on `SyncPage.qml`,
  beside `connectButton`.

Flows:

- Clone: the picker gives the clone URL. The clone of phase 7 (`CloneDialog.qml`) runs with the
  credential kind `"github"`. The title of the new repository is the name on GitHub, or the next
  free title.
- Publish: create the repository on GitHub, set it as the remote, and run the first sync.
- A clone or a publish that fails or that the user cancels leaves no new entry and no folder.

The access line: a classic token needs the scope `repo`. A fine-grained token needs read and
write access to contents. To create repositories it also needs the administration permission.

## Steps

### Step 30: `GitHubClient`

Tests in `tests/tst_githubclient.cpp`.

The tests start a small HTTP server on `127.0.0.1` that answers from test data and records each
request.

| Test | Bug that it catches |
|---|---|
| `allPagesOfRepositoriesAreListed` | An account with 250 repositories shows the first 100 |
| `refusedTokenGivesATokenMessage` | A wrong token shows an empty list with no reason |
| `spentLimitGivesTheResetTime` | A 403 for the request limit shows as "token refused" |
| `createWithoutPermissionSaysSo` | A token with no permission to create shows "not reachable" |
| `existingNameSaysSo` | A name that exists gives a message with no reason |
| `signOutRemovesTheToken` | After a sign-out, the token stays in the keychain |
| `tokenDoesNotFollowARedirect` | A redirect to another host receives the token |
| `tokenIsInNoUrlAndNoLog` | The token shows in a request URL or in the log |

### Step 31: GitHub interface

Tests in `tests/tst_app.cpp`, with the local HTTP server and with Git
remotes in temporary folders.

| Test | Bug that it catches |
|---|---|
| `cancelledCloneLeavesNoRepository` | A clone that stops half-way leaves an entry in the list of repositories |
| `pickerAsksForATokenWithNoAccount` | With no token, the picker shows an empty list |
| `filterNarrowsTheList` | The filter field does nothing |
| `publishSetsTheRemoteAndPushes` | After "Publish", the repository on GitHub is empty |
| `failedPublishLeavesNoRemote` | A publish that fails at the push leaves the remote set, and each later sync fails |
| `syncAfterSignOutAsksForAToken` | After a sign-out, the sync fails with a libgit2 error text |
| `titleOfACloneIsFree` | A clone of `notes` with a repository `notes` in the app makes two equal titles |

### Checklist by hand

The owner runs this list in one sitting, after the pull request of this phase merges. The pull
requests of phases 7 and 8 merge without it. Write the list into the report, with the build to
run and the steps:

1. Phase 7: a repository with a real HTTPS remote and a token. Change a note, sync, and make sure
   that the commit arrives on the remote. Change the note on the remote, sync, and make sure that
   the change arrives in the app.
2. Phase 8: sign in with a real token, list the repositories, clone one, change a note, sync, and
   publish a local repository.
3. Sign out, and make sure that the sync of a repository from GitHub asks for a token.

## Traps

- GitHub needs a user agent header on each API request.
- A fine-grained token can read and write contents and still fail at a create. That is the 403
  case of the table.
- The repositories call also returns repositories of organizations. Show the full name, with the
  owner.
- The email of an account can be empty. Leave the committer email empty then, and let the form
  ask for it.
- Qt can follow redirects by itself. Set the redirect policy of each request.
- The token page of GitHub is a normal web page. Open it with `Qt.openUrlExternally`. Send no
  data of the user with it.

## Out of scope

- OAuth, the device flow and GitHub Apps.
- Other hosts, such as GitLab. The setup form of phase 7 covers them with a URL and a token.
- Issues, pull requests and all other parts of the API.

## Report back

- The declarations of `GitHubClient`.
- The headers and the API version that the documentation gave.
- The checklist by hand for the owner.
- Each difference from this plan, with its reason.
- The surface that phase 9 uses: the credential kinds, the setup form, and the new public types
  and their properties.
