# Phase 3: explorer and navigation

## Goal

After this phase, the user can move through repositories, folders and notes, and can create,
rename, move, pin and delete them. The sidebar, the repositories page, the configuration page and
the recycle bin page work. A note opens as plain text until phase 4. These are steps 12 to 14 of
the version 1 plan.

## Before you start

- Phases 0, 1 and 2 are merged.
- Decisions that apply: D2, D14, D15, D16 and D17.
- Mockups: the drawings "Desktop largo", "Telefono" (list and left drawer), "Repository" and
  "Dialoghi e stati" of the version 1 plan.
- Read `external/qtuilib/docs/components.md` and `external/qtuilib/examples/gallery/` first.

## Requirements

| ID | Requirement | Note for version 1 |
|---|---|---|
| NAV-01 | The main screen must list the notes and subfolders of the current folder of the current repository. | |
| NAV-02 | A breadcrumb bar at the top of the list must show the path of the current folder. | |
| NAV-03 | The user can tap a folder to open it. The user can rename or delete a folder. | |
| NAV-04 | The user can move a folder with all its content to another repository. No file must get lost in the move. | |
| NAV-05 | The user can choose a compact, a normal or a grid layout for the list. | |
| NAV-06 | Each item must show the note title. The user can show the file name in place of the title, or both. | |
| NAV-07 | The user can show a preview of the content under the title, and can set its maximum line count and its text size. | |
| NAV-09 | The user can show an icon for each note type, and can turn the divider between items on or off. | One icon for notes, one for folders |
| NAV-10 | The user can set the corner radius, the padding and the text size of the list items. | |
| NAV-11 | The user can sort notes by title, last edit time, creation time, word count, file name or open count. | With a command that reverses the order (Q-40) |
| NAV-12 | The user can pull the list down to refresh it. If the user turned on that sync trigger, the pull also starts a sync. | The sync part comes in phase 7 |
| NAV-13 | A long-press on a note must start multi-selection. Each later tap must add a note to the selection or remove it. | |
| NAV-14 | The user can copy or move the selected notes to another folder or repository, share them, or delete them. | No share |
| NAV-15 | A delete from the list must move the notes to the recycle bin of the repository. | |
| NAV-16 | The user can bookmark or pin a note from the list. Pinned notes must stay at the top of the list. | See Q-14 |
| NAV-17 | The user can change what the add-note button does. | See Q-18 |
| NAV-18 | After the app creates a note, it must show a short message. The user can turn this message off. | |
| NAV-19 | The user can let the list also show files with other extensions. | |
| NAV-21 | A swipe to the right on the list, or the menu button, must open the left drawer. | |
| NAV-22 | The left drawer must hold repositories, recent notes, attributes and a sync button. | The other sections of the specification are not in version 1 |
| NAV-23 | The user can choose which sections of the left drawer appear. | |
| NAV-24 | The attributes section must list tags, authors and each frontmatter property that the user adds to it. A tap on a value must search for it. | Phase 6 builds the search. This phase sends the request |
| NAV-25 | A long-press on the home button must let the user switch to another repository. | |
| NOTE-04 | The add-note flow must ask for a title. | No template and no note type |
| NOTE-05 | The app must fill a new note with the default text of the repository. | |
| NOTE-10 | When the app replaces characters in the file name, the title on screen must keep the characters that the user typed. | |
| NOTE-15 | The user can set the display format of dates in the notes list and the recycle bin. | |
| REPO-01 | A new repository is a private folder or a Git clone. | Phase 7 adds the clone |
| REPO-02 | A long-press on the add button must create a repository in private storage at once. | |
| REPO-05 | The user can switch repository from the left drawer, hide repositories and sort the repository list. | |
| REPO-06 | At start, the app must open a repository that the user chose, or the last opened note, as the user sets. | |
| GEN-10 | On the first start, the app must open an introduction note. | |
| BIN-02 | By default, the bin must delete items after 7 days. The user can set 0 to 30 days, and 0 keeps items forever. | |
| NFR-11 | The app must work on phones and tablets, in split screen, in desktop mode and with hardware keyboards. | |

The requirement tables of phase 1 give the repository properties and the rules for names.

## What QtUiLib gives

| Need | Component and facts |
|---|---|
| Rows | `ItemDelegate` has `text`, `icon` and `size` only. A row with two lines needs its own `contentItem`. A row is 32 px high at the middle size |
| Swipe on a row | `SwipeDelegate`, with `swipe.right: Button { role: Button.Danger }` |
| Menus | `Menu` and `MenuItem`. QtUiLib has no helper for a menu on right-click or long-press |
| Dialogs | `Dialog` is 520 px wide and is not modal by default. Set `parent: Overlay.overlay`, `anchors.centerIn: parent` and `modal: true` |
| Sheets | `BottomSheet`, at most 640 px wide and 90 percent of the height |
| Messages | `Toast` has `text`, `status`, `iconSource`, `actionText` and `timeout` (4000 ms). Its parent is the overlay |
| Chips and badges | `Chip` (`checkable`, `removable`), `Badge` (`count`, `dot`, `variant`) |
| Inputs | `TextField`, `ComboBox`, `Switch`, `SpinBox`, `SearchField` |
| Icons | `Icon` and `icon.source` take an SVG file and give it one color |
| Colors | `Theme.maps as MapTokens`. For example `maps.colors.background.colorBgContainer`, `maps.colors.text.colorTextSecondary`, `maps.colors.highlight.bg`, `maps.colors.border.colorBorderSecondary` |
| Text sizes | `Label` has `variant`: `Heading1` to `Heading5`, `BodyLarge`, `Body` and `BodySmall` |

The gallery page `examples/gallery/pages/ExamplePage.qml` shows one content in two containers
(lines 134 to 139). At 600 px and more it opens a `Dialog`. Under 600 px it opens a `BottomSheet`.
Do the same for each dialog of QtZettel, with one component that selects the container.

## Design

### C++ types for QML, in `src/app/`

| Type | Role |
|---|---|
| `Workspace` | One object for the whole app. It owns the registry and, for the open repository, the store, the index and the local state with their worker threads. It has the current repository, the current folder and the open note |
| `NoteListModel` | The rows of the current folder: folders first, then notes, pinned notes at the top |
| `RepositoryListModel` | The repositories, with order and hidden flag |
| `AttributeModel` | Tags with counts, authors, and the values of each property that the user added |
| `RecentNotesModel` | The notes that the user opened last, from `LocalState` |
| `BinModel` | The items of the recycle bin |
| `AppConfiguration` | The configuration items of the app, kept with `QSettings` |

Rules:

- A model starts its query on the worker thread and takes the result on the main thread.
- Each load has a number. A model drops a result that has an old number. This stops a slow answer
  for folder A from filling the list of folder B.
- The models never read files. They ask `NoteIndex` and `NoteStore` through `Workspace`.
- A change through `Workspace` updates the store, the index and the local state together.

### Configuration items of this phase

| Item | Values | Default |
|---|---|---|
| List layout | Compact, normal, grid | Normal |
| Row text | Title, file name, both | Title |
| Preview | On or off, 1 to 5 lines, text size | On, 2 lines |
| Note icons | On or off | On |
| Dividers | On or off | On |
| Item radius, padding, text size | Numbers | The values of QtUiLib |
| Sort key and direction | The six keys of NAV-11 | Last edit time, newest first |
| Add button | Ask for the title, or create a fleeting note at once | Ask for the title |
| Message after a new note | On or off | On |
| Other extensions | On or off | Off |
| Date display format | A date pattern | `d MMM yyyy` |
| Sidebar sections | Recent, bookmarks, tags, authors, each added property | All on |
| Start | A repository, or the last opened note | The last opened note |
| Bin expiry | 0 to 30 days, for each repository | 7 |

A fleeting note has no title from the user. Its name is the current time in the date format of the
repository, or in `yyyyMMddHHmmss` for a repository with no date format.

The interface shows a date with `QLocale::toString()` and the date display format, so the names of
months and days are in the language of the system. A file name keeps the English names of phase 1.

### QML

| File | Content |
|---|---|
| `NotesListPane.qml` | Toolbar with the breadcrumb, the sort menu, the layout menu and the refresh button. The list. The selection bar. The add button |
| `Breadcrumb.qml` | One button for each part of the path. Under 600 px it shows the last parts and scrolls sideways |
| `NoteRow.qml`, `FolderRow.qml`, `NoteCard.qml` | The delegates for the compact and normal layouts and for the grid |
| `AdaptiveDialog.qml` | A `Dialog` at 600 px and more, a `BottomSheet` under 600 px |
| `NewNoteDialog.qml` | The title field. Under it, the file name that the app will create |
| `RenameDialog.qml`, `ConfirmDialog.qml` | Rename and confirm |
| `DestinationPicker.qml` | Selects a repository and a folder, for copy and move |
| `Sidebar.qml` | The repository switcher, the sections, the entries for the pages, the sync status |
| `RepositoriesPage.qml`, `RepositoryForm.qml` | The list of repositories and the form of the properties |
| `ConfigurationPage.qml` | The configuration items, in sections. Its label is `Settings` |
| `RecycleBinPage.qml` | The bin: restore, delete forever, expiry |

The note pane shows the title and the plain text of the open note in this phase.

### Gestures and keys

| Action | Touch | Mouse and keyboard |
|---|---|---|
| Open | Tap | Click, or Enter on the current row |
| Start a selection | Long-press | Right-click and "Select", or Command-click |
| Row menu | Long-press, then the selection bar | Right-click |
| Refresh | Pull down | The refresh button, or the standard refresh key |
| Open the sidebar | Swipe from the left edge, or the menu button | The menu button |
| New note | The add button | The add button, or the standard key for "New" |
| New folder, quick actions | Long-press on the add button | Right-click on the add button |
| Delete | The selection bar | The Delete key |
| Rename | The row menu | The row menu, or F2 |

Use a `TapHandler` for right-click and for long-press. Do not depend on the attached
`ContextMenu` for touch: its long-press behavior is not measured.

### Icons

- Use Phosphor regular icons (MIT), through `qtuilib_phosphor_icons()` of QtUiLib. It takes the
  named icons from the npm package `@phosphor-icons/core`, and gives each file the resource path
  `icons/<name>.svg`.
- Run `npm ci --omit=dev` in `external/qtuilib` once, before the configure. Without the package,
  the configure stops with a message. Add the step to the build in `README.md` and to "Build and
  test" in `CLAUDE.md`.
- Call the function in `src/app/CMakeLists.txt`, the folder of `qt_add_qml_module`, and pass its
  list to `RESOURCES`. QML then uses relative paths, such as `icon.source: "icons/list.svg"`.
- The app ships the license of Phosphor. Add
  `external/qtuilib/node_modules/@phosphor-icons/core/LICENSE` to the resources as `icons/LICENSE`.
- The lock file of QtUiLib fixes the version of the package. Its `.npmrc` installs only versions
  that are more than 7 days old.

## Steps

### Step 12: the notes list

Tests in `tests/tst_notelistmodel.cpp` and `tests/tst_app.cpp`.

Build `Workspace`, `NoteListModel`, `AppConfiguration`, the list pane, the breadcrumb, the three
layouts, the sort menu, the refresh and the date format.

| Test | Bug that it catches |
|---|---|
| `folderChangeDuringALoadShowsTheNewFolder` | A slow answer for the old folder fills the list of the new folder |
| `pinnedNoteStaysFirstAfterASortChange` | A pinned note goes down with a new sort key |
| `otherExtensionsShowOnlyWithTheItemOn` | A PDF file shows in the list by default |
| `rowTextFollowsItsItem` | With the item on "file name", a row still shows the title |
| `breadcrumbFollowsTheFolder` | After a tap on a folder, the breadcrumb shows the old path |
| `refreshFindsAFileFromOutside` | A file that another app adds shows only after a restart |
| `listAt390HasNoHorizontalOverflow` | At the width of a phone, a row is wider than the window |

### Step 13: actions on the list

Tests in `tests/tst_workspace.cpp` and `tests/tst_app.cpp`.

Build the dialogs, the add button with its two behaviors, and the message. Build the selection
bar with copy, move, pin and bookmark. Build the recycle bin page.

| Test | Bug that it catches |
|---|---|
| `secondTapOnASelectedNoteDeselectsIt` | After a long-press, a tap on a selected note leaves it selected |
| `typedTitleShowsAfterANameReplacement` | A title with `?` shows in the list with `_` |
| `deleteMovesTheSelectionToTheBin` | A delete from the list removes the files forever |
| `pinChangesOneLineOfTheFile` | A pin rewrites the frontmatter, or lives only on this device |
| `moveToAnotherRepositoryUpdatesBothLists` | After a move, the note shows in both repositories or in none |
| `renameOfAFolderKeepsTheOpenNote` | After a rename of its folder, the open note points at a path that is gone |
| `fleetingNoteGetsANameFromTheClock` | Two fleeting notes in one minute get the same name, and the second replaces the first |
| `restoreFromTheBinShowsInTheList` | A restored note shows only after a refresh |

### Step 14: sidebar, repositories page and configuration page

Tests in `tests/tst_app.cpp` and `tests/tst_repositorylistmodel.cpp`.

Build the sidebar with its sections, the repository switcher, the repositories page with the form,
the configuration page, and the start behavior.

| Test | Bug that it catches |
|---|---|
| `formRefusesATitleThatExists` | The form accepts a title that another repository has |
| `hiddenRepositoryLeavesTheSwitcher` | A hidden repository still shows in the switcher |
| `rightClickOnNewRepositoryCreatesOneAtOnce` | The quick create opens the form |
| `tagRowsShowTheirCounts` | A tag shows the count of another tag after a scan |
| `tapOnAnAttributeValueAsksForASearch` | A tap on a tag does nothing |
| `hiddenSectionStaysHiddenAfterARestart` | A section that the user hid comes back |
| `firstStartOpensTheIntroductionNote` | The first start shows an empty window |
| `startOpensTheLastNote` | With the start item on "last note", the app opens the list of the first repository |
| `switchOfRepositoryResetsTheFolder` | After a switch, the list shows the folder path of the old repository |

The sync button of the sidebar is disabled until phase 7.

## Traps

- `ItemDelegate` of QtUiLib has no place for a second line or for content at the end of the row.
  The gallery adds such content as children with their own positions (`DelegatePage.qml:45-66`).
- A `Drawer` of QtUiLib is modal and 378 px wide. It can open by a drag from the edge. On desktop
  at 900 px and more, the drawer must not exist as an open layer.
- qmllint runs on each QML file in the gate. A call to a C++ method through an untyped property
  gives a warning that fails the gate. Give each property a type.
- `AppConfiguration` must not write under the real application name in tests. Give it its file
  path as a parameter.
- The index answers on another thread. A model must not keep a pointer to a row of the index.

## Out of scope

- View mode and edit mode. Phases 4 and 5.
- The search field and the tag screen. Phase 6. The search button is a placeholder.
- Sync, Git clone and the sync button. Phase 7.
- Share, saved searches, calendar, gallery and citations.

## Report back

- The declarations of `Workspace`, the models and `AppConfiguration`.
- The names of the Phosphor icons that the app takes.
- The object names that the tests use.
- Each difference from this plan, with its reason.
