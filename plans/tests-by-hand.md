# Tests by hand

Nobody tested QtZettel against the real GitHub, in version 1 or in version 2. This file is the one list of the tests
that need a real GitHub account, a real phone or a session with a window. Tick a test when it gives the result to
expect. If it gives another result, write down what the test names under "Write down", and go on with the next test.

The tests of version 1 come first. The tests of version 2 need a sync that works, so do them only after tests 1 and 3
pass. A test that needs the one before it says so. Each test names the phase that built the function.

The steps use the labels that the app shows at the commit of step 56 of phase 17. The button "New" of the list opens
the dialog of a new note. To open its menu, with "New note", "New table", "New folder" and "Import files…", press and
hold "New", or click it with the right button. The steps call this "the menu of "New"".

## Preparation

### Build and start the app

1. Build the app as README.md, "Build", says:

   ```sh
   cmake --preset dev
   cmake --build --preset dev
   ```

2. Start `build/src/app/QtZettel.app`.
3. For the tests on Android, build the APK with `cmake --workflow --preset android`. Install
   `build-android/src/app/android-build-QtZettel/QtZettel.apk` with `adb install`.

### The test repository on GitHub

1. On github.com, make a new private repository, such as `qtzettel-test`. Put no real notes in it: some tests break it
   on purpose.
2. Add one note to it on github.com, such as `a.md` with one line of text.

Test 16 needs one more private repository, such as `qtzettel-large`. Its sync stops for good.

### The tokens

The app uses a personal access token of GitHub. It has no other sign-in. In "Settings", the button "Open" beside
"Account and personal access token" opens the page "GitHub" of the app. Its button "Open the token page of GitHub"
opens `https://github.com/settings/tokens`.

Make these tokens. Give each one an end date of 7 days, so that a token that you forget ends soon.

- Token A, for most tests: a classic token with the scope `repo`. Or a fine-grained token for all repositories of your
  account, with read and write access to "Contents" and to "Administration". "Administration" lets the app make
  repositories.
- Token B, for test 7: a fine-grained token for all repositories, with read and write access to "Contents" and no
  access to "Administration". It cannot make repositories.
- Token C, for test 7: a token of the kind of token A, with the shortest end date that GitHub gives. If you cannot wait
  for its end, revoke it on github.com instead, and write down that you revoked it.

### The second device

Tests 13, 14, 15 and 17 need two devices that sync with one remote. Use one of these:

- A second repository in the same app: "Repositories", "New repository", "Kind" "Git clone", then "Choose from
  GitHub", and clone the test repository again. The clone gets the next free title, such as `qtzettel-test 2`. Switch
  between the two repositories in the switcher at the top of the sidebar.
- The Android emulator with the APK of the app. The lead of phase 17 synced it against a local remote, with a clone
  on the Mac, at commit 37b5b96: both had the same bytes after the sync.

The tests of the app do the first way against a local remote: `tst_App::titleOfACloneIsFree` clones a second
repository of one remote in the app, and `tst_gitrepository` syncs two clones of one remote. Before the tests, make
sure that the device that you choose syncs against a local remote:

1. Make a local bare repository: `git init --bare /tmp/qtzettel-remote.git`.
2. On the Mac, make a repository in the app. Open "Sync", and type `file:///tmp/qtzettel-remote.git` in "Remote URL".
   Press "Connect to a Git remote".
3. Clone the same URL on the second device: "Repositories", "New repository", "Kind" "Git clone", a title, "Save", and
   the URL in "Clone a Git repository". "Save" stays off until the title has text.
4. Change a note on each device, and press "Sync now" on each one, twice. Both devices show both changes.

### If a test fails

Do the same test with version 1, at commit 70b0e6a, in a separate checkout. If version 1 passes, version 2 broke
the function. Write down both results. The tests of version 2 that use a table, an image or a PDF have no version
1: version 1 had no CSV, image or PDF format.

### At the end

1. Revoke tokens A, B and C on `https://github.com/settings/tokens`.
2. Delete the test repositories on github.com: `qtzettel-test`, `qtzettel-large`, and each repository that the tests
   made, such as the ones of tests 4 and 6.
3. In the app, sign out: "Settings", "Open" beside "Account and personal access token", "Sign out".
4. Remove the test repositories from the app, or remove the data folder of the app.

## Version 1

- [ ] 1. Phase 7: a real HTTPS remote with a token.
  1. Make a repository in the app: "Repositories", "New repository", "Kind" "Private", a title, "Save".
  2. Open "Sync" in the sidebar.
  3. In "Remote URL", type the HTTPS URL of `qtzettel-test`, such as `https://github.com/<login>/qtzettel-test.git`.
  4. In "User name", type your GitHub login. In "Password or token", paste token A.
  5. Fill "Committer name" and "Committer email", and press "Connect to a Git remote".
  6. Press "Sync now".
  7. Change the note `a.md`. Press "Sync now".
  8. On github.com, change `a.md` again. Press "Sync now" in the app.

  Expect: after step 6, `a.md` of github.com is in the list. After step 7, the commit is on github.com. After step 8,
  the change of github.com is in the app. The sidebar shows "Synced".

  Write down: the text after "Sync failed:", and the last lines of "Open log".

- [ ] 2. Phase 7: the credentials are asked one time. Do it during tests 1 and 3.

  libgit2 can ask for the credentials again on each request of the server. The app refuses a second request of one
  kind, so each fetch would then stop.

  Expect: no sync of tests 1 and 3 fails with "The remote refused the user name and the password" while the token is
  valid.

  Write down: each sync that fails with that message, with the step of the test.

- [ ] 3. Phase 8: sign in, list, clone and sync.
  1. In "Settings", press "Open" beside "Account and personal access token". Press "Open the token page of GitHub":
     the browser shows the token page.
  2. Paste token A, and press "Sign in".
  3. "Repositories", "New repository", "Kind" "Git clone", "Choose from GitHub".
  4. Type a part of the name of `qtzettel-test` in "Filter".
  5. Select `qtzettel-test`, and press "Clone".
  6. Change a note, and press "Sync now".

  Expect: after step 2, the page shows "Signed in as <login>". After step 3, "Choose a repository" lists your
  repositories, each one with "Private" or "Public". After step 4, the list shows only the names with that text. After
  step 5, the clone runs, with the dialog "Cloning" while it takes time. Then the repository opens with its notes.
  After step 6, the change is on github.com.

  Write down: the message of a failed step, and the number of repositories in the list against the number on
  github.com.

- [ ] 4. Phase 8: publish. Needs test 3.
  1. Make a repository in the app with "Kind" "Private", and add a note.
  2. Open "Sync", and press "Publish to GitHub".
  3. Keep the name in "Name of the repository on GitHub", and press "Publish".
  4. "Repositories", "New repository", "Kind" "Git clone", "Choose from GitHub". Press "New private repository on
     GitHub", type a new name in "Name of the repository on GitHub", and press "Clone".

  Expect: after step 3, the app shows "Published to GitHub", and the notes are in a new private repository on
  github.com. After step 4, a new empty private repository is on github.com, and the app has its clone.

  Write down: the message of a failed step, and whether the repository on github.com is private.

- [ ] 5. Phase 8: sign out. Needs test 3.
  1. In "Settings", press "Open" beside "Account and personal access token", then "Sign out".
  2. Open the repository of test 3, and press "Sync now".

  Expect: the sync fails, and the "Sync" page shows the button "Sign in to GitHub".

  Write down: the text after "Sync failed:".

- [ ] 6. Phase 8: publish with a name that exists. Needs test 3, signed in again with token A.
  1. Make a repository in the app with "Kind" "Private". Open "Sync", "Publish to GitHub".
  2. Type the name `qtzettel-test`, and press "Publish".
  3. Make a publish fail after GitHub made the repository: start a publish with a new name, and turn off the network
     of the Mac just after you press "Publish". If the publish passes, delete that repository on github.com, and try
     again a little sooner.
  4. Turn the network on, and publish again with the same name.

  Expect: after step 2, the app shows "A repository with this name exists". After step 4, the empty repository of step
  3 stays on github.com, and the app shows "A repository with this name exists". The app has no button to connect to
  it: this is a known gap of phase 8.

  Write down: the messages, and whether an empty repository stays on github.com after step 3.

- [ ] 7. Phase 8: a token with too few rights, and a token that ended.
  1. Sign out, and sign in with token B.
  2. Make a repository with "Kind" "Private", open "Sync", "Publish to GitHub", and press "Publish".
  3. Sign out, and sign in with token C. Clone `qtzettel-test` from the picker.
  4. After the end date of token C, or after you revoke it, press "Sync now".

  Expect: after step 2, the app shows "The token cannot create repositories". After step 4, the sync fails with
  "The remote refused the user name and the password", or with the message of GitHub about the token.

  Write down: both messages, and whether you revoked token C or let it end.

- [ ] 8. Phase 8: a repository renamed on github.com. Needs test 3.
  1. On github.com, rename `qtzettel-test` to `qtzettel-test-renamed`.
  2. In the app, open the clone of test 3, change a note, and press "Sync now".

  Expect: the sync passes. GitHub answers the old URL with a redirect to the new name on the same host. The token goes
  only to `github.com`.

  Write down: the text after "Sync failed:", if any. Rename the repository back after the test.

- [ ] 9. Phase 9: SSH with a key of the key manager.
  1. In "Settings", press "Open" beside "Keys and known hosts". Press "Generate a key", type a name, and press
     "Generate".
  2. Click the row of the new key: a dialog shows its public key. Press "Copy", and add the public key to your account
     on github.com, in "SSH and GPG keys".
  3. Make a repository with "Kind" "Private". Open "Sync", and type the SSH URL of `qtzettel-test`, such as
     `git@github.com:<login>/qtzettel-test.git`, in "Remote URL".
  4. In "SSH key", choose the key of step 1, and press "Connect to a Git remote".
  5. Press "Sync now".

  Expect: the first sync shows "Unknown host" with the key of `github.com`. Compare it with the keys that GitHub lists
  in its documentation, "GitHub's SSH key fingerprints". Press "Trust": the sync passes. The host is in "Known hosts".

  Write down: the fingerprint that the app shows, and the message of a failed sync.

- [ ] 10. Phase 10: tests 3 and 1 on a real Android phone, if there is one.

  Install the APK as the preparation says. Do test 3, then test 1.

  Expect: the results of tests 3 and 1.

  Write down: the model of the phone, the Android version, and the step that fails.

- [ ] 11. Phase 8: a token that the store lost.
  1. Sign in with token A.
  2. Quit the app. In "Keychain Access", delete the password of the service `QtZettel` with the account
     `github/token`.
  3. Start the app, and open "Choose from GitHub".

  Expect: the account shows as signed out, and the picker shows "Sign in to GitHub".

  Write down: what the GitHub page and the picker show.

- [ ] 12. Phase 8: the checklist of PR #19 of version 1, with a real token. Its items 1 to 5 are tests 1, 3, 4, 5
  and 2 of this list, with the labels of now. Tick this test when those five tests pass.

## Version 2

- [ ] 13. Phase 13: two rows next to each other in a CSV file. Needs the second device.
  1. On the first device, make a table: the menu of "New", "New table". Add three rows, and sync both devices.
  2. Turn off the network of both devices, or do not sync.
  3. On the first device, change row 2. On the second device, change row 3.
  4. Sync the first device, then the second one, then the first one again.

  Expect: both changed rows are on both devices, and no conflict copy is made.

  Write down: the rows on each device, and the lines of "Open log".

- [ ] 14. Phase 13: one cell changed in two ways. Needs the second device.
  1. Change one cell of the table of test 13 on the first device. Change the same cell in another way on the second
     device.
  2. Sync the first device, then the second one, then the first one again.

  Expect: the merge runs on the second device, which keeps its own table under the name. The table of the first
  device goes to a copy with a name such as `data (conflict 2026-12-18 101500).csv`. The last sync brings both files
  to the first device. So both devices have the table of the second device under the name, and the table of the first
  device in the copy.

  Write down: the files of the folder on each device.

- [ ] 15. Phase 14: two images with one name. Needs the second device.
  1. On the first device, import an image with the menu of "New", "Import files…". On the second device, import
     another image with the same file name.
  2. Sync the first device, then the second one, then the first one again.

  Expect: the merge runs on the second device, which keeps its own image under the name. The image of the first device
  goes to a copy with a name such as `photo (conflict 2026-12-18 101500).jpg`. So both devices have the image of the
  second device under the name, and the image of the first device in the copy.

  Write down: the files of the folder on each device.

- [ ] 16. Phase 14: large files. Use `qtzettel-large` and its own clone. Do this test last: its sync stops for good.
  1. Import a file of 60 MB with the menu of "New", "Import files…", and press "Sync now".
  2. Import a file over 100 MiB. The app asks "Import large files?". Press "Import all".
  3. Press "Sync now", one time.

  Expect: after step 1, the sync passes. GitHub warns about the size in the lines of "Open log". After step 3, the
  sync fails with "pre-receive hook declined", then the lines of GitHub, such as "exceeds GitHub's file size limit of
  100.00 MB". The app tries the push one time.

  Write down: the text after "Sync failed:", the lines of "Open log", and the number of pushes in the log.

- [ ] 17. Phase 16: a PDF that the other device replaces. Needs the second device.
  1. Add a PDF of 20 pages or more, and sync both devices.
  2. On the first device, open the PDF and scroll to page 10.
  3. On the second device, replace the PDF with another one of the same name, and sync.
  4. Press "Sync now" on the first device, with the PDF still open.

  Expect: the first device shows the new PDF at page 10.

  Write down: the page that the view shows, and any message.

- [ ] 18. Phase 16 and phase 14: pinch on a real touch screen.
  1. Open a PDF. Put two fingers on a word, and pinch out and in.
  2. Open an image, and do the same on a detail of the image.

  Expect: the point under the fingers stays under the fingers.

  Write down: the device, and how far the point moves.

- [ ] 19. Phase 14: an image drawn smaller than its size on a real Android phone.
  1. Import a JPEG of 4 MP and a JPEG of 100 MP.
  2. Open each one. The view starts at "Fit to window".

  Expect: both show at normal brightness. On the emulator, both are dark or black, because `glGenerateMipmap` fails
  for `mipmap: true` in `ImageView.qml`.

  Write down: the phone, the Android version, and how each image looks.

- [ ] 20. Phase 14: import from a cloud provider on Android.
  1. In the list, open the menu of "New", and press "Import files…".
  2. In the picker of Android, choose a file of a cloud provider, such as Google Drive.

  Expect: the app shows "Imported <name>.", and the file opens.

  Write down: the provider, and the message of a failed import.

- [ ] 21. Phase 10 and phase 17: the Back button of Android on a real phone. Do each step with the button, then with
  the gesture.
  1. Open a document, and press Back: the list shows.
  2. Open "Settings", and press Back: the page before shows.
  3. Open a folder, and press Back: the folder above shows.
  4. Open the sidebar, and press Back: it closes.
  5. Open a dialog, such as "New folder" of the menu of "New", and press Back: it closes.
  6. In a note, type `[[` to open the link picker, and press Back: it closes.
  7. Turn on "Focus mode" in the editor, and press Back.
  8. Hold Back.
  9. At the top folder of a repository, press Back.
  10. Open the keyboard of the screen in a note, and press Back.

  Expect: each step goes back one step. Step 7 ends focus mode or closes the note. Step 8 goes back one step only.
  Step 9 leaves the app. Step 10 only hides the keyboard, and the next Back goes back.

  Write down: each step that does another thing, with the button or the gesture, and what step 7 did.

- [ ] 22. Phase 12 to phase 16: a hardware keyboard on macOS.
  1. Press Tab several times: the focus reaches the sidebar, the list and the bar of the document.
  2. Select a table in the list, and press Return: it opens. Type in a cell, and press Return and Escape: the cell
     takes the text, and the edit ends.
  3. Open an image. Press Command+= and Command+-: the image zooms in and out.
  4. Open a PDF. Press Command+F, type a word, and press Return and Escape. Press Home and End.

  Expect: the result of each step. In the PDF, Return goes to the next match, Escape ends the search, Home shows the
  first page and End the last one.

  Write down: each key that does nothing or another thing.

- [ ] 23. Phase 14: a drag from Photos and a drop from Finder.
  1. Drag a photo from Photos into the list of the app.
  2. Drag a file from Finder into the list of the app.

  Expect: the app copies each file into the folder of the list. The photo stays in Photos, and the file stays in its
  folder in Finder.

  Write down: whether the original stays, and the name of the copy.

- [ ] 24. Phase 14: a HEIC photo of an iPhone.
  1. Import a HEIC photo with the menu of "New", "Import files…", on macOS and on Android.

  Expect: on macOS, the photo opens. On Android, the image readers have no HEIC, so the file has no format. The
  import says "A file of a type with no format shows in the list only with the switch "Files of other types" of the
  settings.", and the file shows in the list only with that switch on.

  Write down: what each system shows.
