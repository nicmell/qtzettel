# Phase 1: repositories and files

## Goal

After this phase, the core can keep a list of repositories and can read, write, name, move and
delete note files. It has the per-repository configuration and a recycle bin. The phase has no
interface. These are steps 3 to 6 of the version 1 plan.

## Before you start

- Phase 0 is merged. Its report is the description of pull request #7.
- StorageKit 0.1.1 is merged, and the submodule points at it. `NoteStore` needs its root checks,
  `NewOnly`, `File::handle()` and a `Dir::rename` that replaces a file.
- Decisions that apply: D1, D2, D14 and D18.
- All types of this phase live in `src/core/` and have tests with no window.
- `qtzettel_core` links StorageKit as `PRIVATE`. If a public header of a type includes a header of
  StorageKit, link it as `PUBLIC`.

## Requirements

| ID | Requirement |
|---|---|
| GEN-01 | The app must store each note as one plain-text file. Other apps must be able to read and change the same file. |
| GEN-02 | The app must save each edit directly to the note file, with no import or export step. |
| GEN-10 | On the first start, the app must open an introduction note. A ready repository in private storage must let the user write before adding a folder. |
| REPO-01 | In version 1 a new repository is a private folder or a Git clone. Phase 7 adds the clone. |
| REPO-02 | A long-press on the add button must create a repository in private storage at once. |
| REPO-03 | The app must read every supported file in the repository folder and its subfolders. It must write edits back to the same files. |
| REPO-05 | The user can switch repository from the left drawer, hide repositories and sort the repository list. |
| REPO-06 | At start, the app must open a repository that the user chose, or the last opened note, as the user sets. |
| REPO-07 | The app must accept these note extensions: `md`, `txt`, `text`, `mkd`, `mdwn`, `mdown`, `mdtxt`, `mdtext` and `markdown`. |
| REPO-13 | Each repository must have four more properties: `uid_regex`, `mount`, `excluded_paths` and `excluded_tags`. The app must store them in its configuration folder, under the path of the repository. |
| REPO-14 | `uid_regex` is a regular expression. Its match in the file name must become the note ID. |
| REPO-17 | `excluded_paths` is a list of path patterns. Files and folders that match must not appear in the notes list. |
| REPO-19 | `excluded_tags` is a list of tags that the app must ignore in the repository. |
| REPO-20 | Sync must carry the configuration folder to the other devices. |
| NOTE-01 | The app must treat each file with a supported extension in a repository as a note. |
| NOTE-07 | If the repository has a date format, the file name of a new note must contain the current date and time in that format. |
| NOTE-08 | File names must not contain control characters or the ten characters `/ \ < > : " \| ? * %`. When the user creates or renames a note, the app must replace these characters. |
| NOTE-09 | The app must accept in file names the letters of any script, combining marks, emoji and other punctuation, such as `# & ! @ [ ] ( ) , ~`. |
| NOTE-10 | When the app replaces characters in the file name, the title on screen must keep the characters that the user typed. |
| NOTE-11 | When the user renames a note and leaves out the extension, the app must keep the old extension. |
| NOTE-19 | If another app or a sync changed or deleted the file after edit mode opened it, a save must not overwrite the file. |
| NOTE-20 | In that case, the app must write the editor text to a conflict copy next to the note, with a name such as `Ideas (conflict 2026-03-05 091500).md`. |
| NAV-03 | The user can rename or delete a folder. |
| NAV-04 | The user can move a folder with all its content to another repository. No file must get lost in the move. |
| NAV-14 | The user can copy or move the selected notes to another folder or repository, or delete them. |
| NAV-15 | A delete from the list must move the notes to the recycle bin of the repository. |
| BIN-01 | Each repository must have its own recycle bin, which is on by default. |
| BIN-02 | By default, the bin must delete items after 7 days. The user can set 0 to 30 days, and 0 keeps items forever. |
| BIN-03 | A restore must put the file back in the folder that it came from. |
| NFR-07 | Bulk delete and bulk move must work on more than 999 files at once. |
| NFR-09 | The app must never overwrite a change from outside without a copy. |

Each repository has these properties:

| Property | Behavior |
|---|---|
| Title | Must be unique. Can change later and can contain spaces and dots. |
| Icon | Appears in the sidebar and in the list of repositories. |
| Default text | Text for new notes, with the variables `$title$`, `$id$`, `$filename$` and `$$<pattern>$$`. The first value holds only the title. |
| Date format | A date pattern. New note names get the current date and time in it. |
| File extension | The extension of new notes. |
| Title source | Default, frontmatter, first heading, file name or first line. Phase 2 uses it. |

File formats:

- A note file has LF or CRLF line endings. A save keeps the line ending of the file.
- A conflict copy has the name `<name> (conflict yyyy-MM-dd HHmmss).<extension>`, in the folder
  of the note.
- A date pattern is a format of `QDateTime::toString()`, such as `yyyy`, `MM`, `dd`, `HH`, `mm`,
  `ss` and `ddd`. Text in single quotes is literal.
- The repository configuration is a JSON object in `.qtzettel/config.json`.

The patterns of `excluded_paths` follow these rules:

- Each pattern starts with `/` at the repository root and uses `/` as the separator.
- A pattern that ends with `/` matches a folder and all its content.
- A pattern is a wildcard of `QRegularExpression::wildcardToRegularExpression()` with
  `NonPathWildcardConversion`. `*` matches any run of characters, `/` too. `?` matches exactly
  one character.
- Each other character matches itself. A pattern has no sets: `[` and `]` are part of a name, as
  NOTE-09 allows.
- An empty pattern matches nothing.

Example: `"excluded_paths": ["/archive/", "/*.tmp", "/draft-?.md"]`. With `uid_regex` set to
`^\d{8}`, the file `20260305 Budget.md` gets the ID `20260305`.

## Design

| Type | Role |
|---|---|
| `AppPaths` | Gives each path of the table "Data of the app" in `README.md`, from one base folder |
| `RepositoryRegistry` | The list of repositories and their properties, kept in `repositories.json` |
| `TextVariables` | Replaces `$title$`, `$id$`, `$filename$` and `$$<pattern>$$` in a text |
| `FileNames` | The rules for the name of a note file |
| `NoteStore` | File work inside one repository, with paths relative to its root |
| `safeWrite()` | A function that replaces a whole file through a temporary file and a rename |
| `RepositoryConfig` | Reads and writes `.qtzettel/config.json`. Matches the exclusion patterns |
| `RecycleBin` | The bin of one repository |

Rules for all of them:

- A type takes its folders and the clock as parameters. No type reads the real data folder or the
  system time by itself.
- The functions block. A caller that has a window runs them on a worker thread.
- A function reports a failure in its return value.

### `RepositoryRegistry`

A repository has an ID and a title. The ID is a UUID, and it is the folder name under
`repositories/`. A rename changes the title only, so the folder stays.

Functions: list, create with a title, create at once, rename, hide, reorder, remove, change the
properties, and make the first repository.

- Create refuses an empty title and a title that exists. The comparison ignores letter case.
- Create at once (REPO-02) uses the first free title of `Notes`, `Notes 2`, `Notes 3`.
- The first repository (GEN-10): for an empty list, the registry creates `Notes` and writes one
  introduction note, `Welcome.md`. Write a short text of your own for it.
- The default of the property "Default text" is `# $title$` and an empty line. With this default,
  the first heading keeps the title that the user typed (NOTE-10).
- The other defaults: no date format, extension `md`, title source Default, bin expiry 7 days.
- The registry also keeps the start preference of REPO-06: a repository, or the last opened note.
- Write `repositories.json` with `safeWrite()`.

### Dates and `TextVariables`

`QDateTime::toString()` formats the date of a new note name, of a conflict copy and of a
`$$<pattern>$$` variable. It takes the names of months and days from the C locale, so they are
English whatever the locale of the system. Then two devices give one note the same name.

`TextVariables` takes the values and the clock from the caller. Phase 5 adds `$uuid$` for
snippets, and phase 4 adds the view-mode variables.

### `FileNames`

- Replace each control character and each of the ten forbidden characters with `_` (Q-01).
- Keep all other characters (NOTE-09).
- The name of a new note is the title plus the extension of the repository. With a date format,
  it is the date, one space, the title and the extension (Q-02).
- For a name that exists, add a space and the first free number from 2.
- Compare names with no regard to letter case. The default volume of macOS does the same.
- A rename with no extension keeps the old extension (NOTE-11).

### `NoteStore`

One `NoteStore` works on one repository root, through `Dir` and `File` of StorageKit.
All paths are relative to the root.

| Function | Behavior |
|---|---|
| List a folder | Folders and files, with size and time. It hides each name that starts with a dot |
| Read a note | The text, the line ending, the byte order mark, a flag for a lossless save, and a stamp |
| Save a note | Takes the stamp from the read. Returns the new stamp, or the path of a conflict copy |
| Create a note | Takes a folder and a title. Fills the note from the default text. Returns the path |
| Rename | A note or a folder. It refuses a name that exists |
| Make a folder | One level |
| Copy and move | A list of notes or folders, to a folder of this store or of another store |
| Remove a tree | Depth first. `RecycleBin` uses it for "delete forever" |

A stamp is the size, the modification time and a hash of the bytes.

Save does these steps:

1. Read the size and the time of the file now.
2. If the file is missing, or the size or the time differ from the stamp, read the file and
   compare the hash.
3. If the hash differs or the file is missing, write the text to a conflict copy and return its
   path. Do not touch the note.
4. In the other case, write the text with `safeWrite()`, with the line ending of the read.

A note is UTF-8, or UTF-16 or UTF-32 with a byte order mark (Q-36).
`QStringConverter::encodingForData()` reads the mark. Read removes the mark from the text and
reports its encoding. Save writes the mark and the text in that encoding.

If the encoding of its text does not give back the bytes of a file, the file opens read-only. A
file that is not valid UTF-8 is an example. Save refuses such a file. The decoders of Qt report no
error for a UTF-16 or UTF-32 file that ends inside a character, so read compares the bytes.

A file with both line endings takes the ending of its first line.

A move to another repository copies each file, makes sure that each copy exists with the same
size, and only then removes the source. A move inside one repository is one rename.

A new file never replaces a file that exists. `Dir::rename` and the last step of `safeWrite()`
replace a file of the same name without a word. So a new note, a conflict copy, and each copy or
move first make sure that the target name is free. If it is not free, they take the next free
name of `FileNames`. Without this rule, two conflict copies in one second get one name.

### `safeWrite()`

`safeWrite()` replaces a whole file, or leaves the old file as it was. It follows the save in the
README of StorageKit:

1. Open `.<name>.<8 hex digits>.tmp` in the folder of the target with `WriteOnly | NewOnly`.
   Phase 7 relies on this name.
2. Write the bytes. On macOS, call `fcntl()` with `F_FULLFSYNC` on `handle()`. On other systems,
   call `fsync()` on `handle()`.
3. Close the file, and rename it over the target. `Dir::rename` replaces a file that exists.
4. If a step fails, remove the temporary file and report the failure.

On macOS, `fsync()` sends the data to the drive, but the drive can write it later and in another
order (`man 2 fsync`). After a power loss, the rename can then stay without the data.
`F_FULLFSYNC` flushes the whole cache of the drive, so it is slow. A bulk copy, such as a move of
1200 files, calls `fsync()` for each file and `F_FULLFSYNC` one time. That call comes after the
copies and before the remove of the sources.

Each file that the app writes goes through `safeWrite()`: notes, conflict copies,
`repositories.json`, the index of the bin and `.qtzettel/config.json`.

### `RepositoryConfig`

- The file is `.qtzettel/config.json` (D18), a JSON object. It holds the texts `uid_regex` and
  `mount`, and the arrays of texts `excluded_paths` and `excluded_tags`.
- A save reads the file again and changes only the keys that the app set. Each other key stays:
  a key that another version of the app wrote, and a change from another device.
- A save writes the whole object again through `QJsonDocument`, so the order of the keys and the
  white space change.
- A value of another type reads as empty.
- An empty file, or a file of white space, is an empty configuration.
- Each other file that does not hold a JSON object is an error, and a save does not change it.
  The JSON parser of Qt also refuses a file that is not valid UTF-8.
- `mount` has no effect on desktop. Keep its value.
- `*` in a pattern also matches `/` (default REPO-17).
- Tags in `excluded_tags` compare with no regard to letter case.

### `RecycleBin`

The bin of a repository is `<data>/trash/<id>/`. It is outside the repository folder, so Git does
not see it (D14).

- Each deleted file or folder gets its own folder with a new ID, and one entry in `index.json`
  with the old path and the time of the delete.
- A delete writes the entries first and then moves the items. A move that fails drops its entry.
  So an item in the bin always has an entry, also after the app stops during a delete.
- Restore puts the item back at its old path and makes missing folders. If a file with that name
  exists now, restore uses the next free name.
- The caller runs `deleteExpired()` at the start of the app and after each delete. A delete does
  not run the expiry, so an item that the expiry cannot remove never fails a delete. A value of 0
  days keeps all items.
- The bin and the repositories are in one data folder, on one volume. A `Dir` on the data folder
  moves an item with one `Dir::rename`, with no copy.

## Steps

### Step 3: `RepositoryRegistry`

Tests in `tests/tst_repositoryregistry.cpp`.

| Test | Bug that it catches |
|---|---|
| `createRefusesATitleThatExists` | Two repositories have the same title, and the switch opens the wrong one |
| `orderAndHiddenFlagSurviveAReload` | After a restart, the order and the hidden repositories are lost |
| `createAtOnceGivesAFreeTitle` | The second quick repository gets the title of the first |
| `firstStartMakesARepositoryWithAnIntroductionNote` | The first start shows no repository and no note |
| `renameKeepsTheFolder` | A rename of the title loses the folder of the repository |
| `removeLeavesTheOtherRepositories` | The remove of one repository deletes files of another one |

Build `AppPaths` in this step.

### Step 4: `NoteStore`, names and dates

Tests in `tests/tst_notestore.cpp` and `tests/tst_filenames.cpp`.

| Test | Bug that it catches |
|---|---|
| `saveWritesAConflictCopyAfterAnOutsideChange` | Another app changes the file after the read, and the save replaces that change |
| `saveWritesAConflictCopyAfterAnOutsideDelete` | Another app deletes the file, and the save creates it again with no copy |
| `saveKeepsCrlfLineEndings` | A save of a CRLF file rewrites each line |
| `sameContentWithANewTimeIsNotAConflict` | A touch of the file with no change makes a conflict copy at each save |
| `renameWithoutExtensionKeepsTheOldExtension` | A rename to `Ideas` loses `.md`, and the file is no longer a note |
| `renameRefusesANameThatExists` | A rename to the name of another note replaces that note |
| `failedSaveKeepsTheOldContent` | A save that fails half-way leaves a short or empty note |
| `noTemporaryFileStaysAfterASave` | Each save leaves a file `.<name>.<8 hex digits>.tmp` next to the note |
| `forbiddenCharactersBecomeUnderscores` | A title with `?` gives a file name that other systems refuse |
| `firstHeadingKeepsTheTypedTitle` | After a replacement in the file name, the note shows the changed name as its title |
| `newNoteNameStartsWithTheDate` | A repository with a date format creates names with no date |
| `secondNoteWithTheSameTitleGetsItsOwnName` | A new note with a title that exists replaces the old note |
| `namesThatDifferOnlyInCaseAreOneName` | `Note.md` and `note.md` are treated as two files, and one write replaces the other |
| `namesInTwoUnicodeFormsAreOneName` | `Café.md` in two Unicode forms is treated as two files, and on APFS one write replaces the other |
| `moveOf1200FilesToAnotherRepositoryLosesNone` | A bulk move stops after 999 files |
| `stoppedMoveKeepsEachFileOnOneSide` | A move that fails half-way leaves files in no repository |
| `listOfAMissingFolderIsAnError` | A missing folder looks like an empty folder |
| `fileThatASaveCannotKeepOpensReadOnly` | A save writes replacement characters over a file in another encoding, or replaces the last byte of a cut UTF-16 file with U+FFFD |
| `moveOntoANameThatExistsKeepsBothNotes` | A move into a folder with a note of the same name replaces that note |
| `secondConflictCopyInOneSecondKeepsTheFirst` | Two saves with a conflict in one second leave one conflict copy, and the text of the first save is lost |
| `saveKeepsTheByteOrderMark` | A note that starts with a byte order mark loses it at the first save |
| `utf16NoteSavesInUtf16` | A UTF-16 note from Windows opens read-only, or its save writes UTF-8 |
| `newNoteNameIsTheSameInEveryLocale` | With an Italian locale, `MMM` gives `mar`, and two devices name one note in two ways |

### Step 5: `RepositoryConfig`

Tests in `tests/tst_repositoryconfig.cpp`.

| Test | Bug that it catches |
|---|---|
| `folderPatternExcludesItsContent` | `/archive/` hides the folder, and its notes still show |
| `questionMarkMatchesOneCharacter` | `/draft-?.md` also hides `draft-10.md` |
| `starMatchesAnyRun` | `/*.tmp` misses a file in a subfolder |
| `uidRegexGivesTheNoteId` | `^\d{8}` on `20260305 Budget.md` gives no ID |
| `brokenRegexGivesNoIdAndNoCrash` | A `uid_regex` that does not compile stops the scan |
| `unknownKeysSurviveASave` | A save drops a key that another version of the app wrote |
| `saveRefusesAFileThatIsNotJson` | A save over a file with the conflict markers of a merge replaces both versions |

### Step 6: `RecycleBin`

Tests in `tests/tst_recyclebin.cpp`.

| Test | Bug that it catches |
|---|---|
| `restoreMakesTheMissingFolder` | The folder of a deleted note is gone, and restore puts the note in the root |
| `zeroDaysKeepsAllItems` | An expiry of 0 deletes each item at once |
| `itemsPastTheExpiryAreDeleted` | Old items stay forever and the bin grows |
| `twoDeletedFilesWithTheSameNameBothRestore` | The second delete replaces the first file in the bin |
| `restoreDoesNotReplaceANewFile` | A new note has the old name, and restore replaces it |
| `deleteOf1200FilesMovesAll` | A bulk delete stops after 999 files |

## Traps

- `Dir` of StorageKit returns `bool` and drops the error code. `entryInfoList` returns an empty
  list for an error. Call `exists()` first, to tell a missing folder from an empty one.
- `File::open(WriteOnly)` truncates the file in place. Write each file with `safeWrite()`.
- `Dir::rename` replaces a file that exists, as `rename(2)` does. When it renames a folder, it
  also replaces an empty folder of the new name. Before a rename that the user asks for, make sure
  that no other file has the new name. `File::rename` refuses a name that exists, and allows a
  change of letter case only.
- `entryInfoList` with `QDir::NoFilter` lists the names that start with a dot. With other
  filters it drops them, unless the filters hold `QDir::Hidden`.
- StorageKit has no copy, no recursive remove and no way to set a file time. `NoteStore` builds
  the first two. A copy has a new time.
- `mkdir` makes one level, and an open does not make the folder of the file.
- The local backend follows symbolic links. A link shows as its target. Do not add code for
  links: phase 7 stops Git from creating them.
- StorageKit does not change the Unicode form of a name. Do not compare names byte by byte. Ask
  the folder listing.
- `FileInfo` has no creation time. Phase 2 uses the modification time for that.

## Out of scope

- The interface for repositories and for the bin. Phase 3 builds it.
- The index, titles and note IDs from frontmatter. Phase 2.
- Git clone as a repository kind, and the sync properties. Phase 7.
- Repositories in a folder that the user picks.

## Report back

- The final declarations of the seven types.
- The JSON form of `repositories.json` and of the bin index.
- Each difference from this plan, with its reason.
- Each StorageKit behavior that the plan did not list.
- The time of each test with 1200 files.
