# Phase 4: viewer

## Goal

After this phase, an open note shows in view mode, with all elements of the dialect. Links, tasks,
tags, variables and the contents list work. The right panel and the note information dialog work.
These are steps 15 to 17 of the version 1 plan.

## Before you start

- Phases 0 to 2 are merged, and phase 3 is in review. Read the report of pull request #12. The
  facts of phase 3 that this phase uses are in this plan.
- The branch `phase-4-viewer` starts from the tip of phase 3, in the main checkout. The fixes of
  phase 3 come from `main`: before each step, merge `origin/main` if it has new commits, as "How a
  phase is built" in `plans/README.md` says.
- The main checkout needs `npm ci --omit=dev` in `external/qtuilib` one time, for the icons of
  phase 3. The lead runs it at the fork.
- Decisions that apply: D3, D6, D7, D8, D9, D16 and D17.
- Mockups: the drawings "Desktop largo", "Desktop, nota in edit mode" (for the right panel),
  "Telefono" and "Dialoghi e stati" of the version 1 plan. The section "Mockups" of the plan of
  phase 3 gives the layout of the panes in words.
- The block model of phase 2 is in `src/core/markdowndocument.h`:
  - An image is an inline node, `InlineType::Image`, with its source and the width of its `img`
    tag.
  - A task is `None`, `Open` or `Done`.
  - There is no HTML block. Phase 2 turns an HTML block into a paragraph and drops block tags.
  - The definitions of the footnotes come last, in the order of their first use. Each has its
    number from md4c.
  - A block has its first and its last source line, 0-based.
- Phase 2 also gives `MarkdownParser::parse()` with `InlineMath::Off` for VIEW-11, `NoteMetadata`
  with the counts and the note ID, `LinkResolver::resolve()`, `findHeading()`,
  `NoteIndex::headings()` and `NoteIndex::backlinks()`.
- Phase 3 gives these, in `src/app/`:
  - `Workspace`. A write of `notePath` opens a note, and an empty path closes it. `noteTitle` and
    `noteText` give the open note. A write of `folder` opens a folder. `Workspace` records each
    open with `LocalState::recordOpen()`, and does all file and database work on its worker
    thread.
  - `NoteLinkModel` in `notelinkmodels.h`: a list of notes with `open(row)`, the base of
    `RecentNotesModel` and `BookmarkModel`.
  - `AppConfiguration`: the configuration items, in an INI file.
  - The rule of `CLAUDE.md` for QML: a QML file calls methods only on the objects that it declares
    by id, and writes the `FINAL` properties of the objects that it gets. A call through a
    property fails the gate.
  - `QTZETTEL_SHOTS=<folder> build/tests/tst_app saveShots` saves grabs of the window.

## Requirements

| ID | Requirement | Note for version 1 |
|---|---|---|
| VIEW-01 | View mode must render CommonMark 0.30 with the extensions of the dialect table. | The table is in the plan of phase 2 |
| VIEW-02 | A tap on a task checkbox must tick or untick the task and save the file. | |
| VIEW-03 | A tap on a code block must copy its content. Long code lines must scroll sideways. | |
| VIEW-05 | A long-press on a link must show its target. Links in tasks and tables must open on tap. | |
| VIEW-06 | Web links must open in a browser tab inside the app. Links to other files must open in the matching app. | On desktop both open with the system |
| VIEW-07 | The user can search text in the open note and step to the previous or next match. | |
| VIEW-08 | The user can zoom with two fingers, or turn zoom off. | Also with the standard zoom keys. Zoom is always on: no switch |
| VIEW-10 | The user can choose the effect of a single line break in the source: a new line or a space. | Not in version 1. A single line break is a space, as in CommonMark |
| VIEW-11 | The user can turn off inline math with single dollar signs, which clashes with prices. The user can set the text size of formulas. | A formula shows as its source (D6), so it has no text size of its own |
| VIEW-12 | A tap on an image must open a viewer with all images of the note. The user can open an image in another app. | A tap opens the image with the system. No viewer in the app |
| VIEW-13 | Online images must open in a web view inside the app. | A tap opens them with the system, as VIEW-12 |
| VIEW-14 | An image path must resolve from the folder of the note. A path that starts with `/` must resolve from the repository root. Image extensions must match in any letter case. | |
| NOTE-02 | Each note must have a view mode and an edit mode. The user can choose the mode in which notes open. | Phase 5 adds edit mode |
| NOTE-03 | A double tap in view mode must switch to edit mode. | This phase sends the request |
| NOTE-12 | The app must count how often the user opens each note. | `Workspace` of phase 3 counts each open |
| NOTE-16 | The note information dialog must show the word count, character count, reading time and backlinks of the note. | |
| NOTE-17 | From the dialog, the user can rename, delete and share the note. | No share |
| NOTE-18 | A long-press on the title in the dialog must show the note ID. | The dialog shows the note ID as a row. No long-press |
| NAV-26 | The right drawer must have four tabs: outline, navigation history, backlinks and tags. | Three tabs: outline, backlinks and tags. No memo and no history |
| NAV-27 | The outline tab must list the headings of the open note. A tap on a heading must scroll the note to it. | |
| NAV-28 | The outline must leave out heading-like lines inside code blocks. | |
| NAV-29 | The navigation tab must list the notes that the user opened, newest first. A long-press must pin or unpin an entry. | Not in version 1. The recent notes of the sidebar (phase 3) cover it |
| NAV-30 | The backlinks tab must list the notes that link to the open note. A tap must open that note. | |
| NAV-31 | The tags tab must list tags. | The tags of the open note (Q-16) |
| TAG-09 | A tap on a tag in a note must search for that tag. | Phase 6 builds the search. This phase sends the request |
| FM-05 | In view mode, `${key}$` in the body must show the value of that frontmatter key. The file text must not change. | |
| FM-06 | A list value must also work in `${key}$`. | Joined with a comma and a space (Q-34) |
| FM-07 | The built-in body variables in the table below must work in view mode. | |
| FM-08 | The user can turn variable replacement off. | Not in version 1. Variables always show their values |
| TOC-01 | In view mode, `[TOC]` anywhere in a note must show a table of contents of its headings at that place. | |
| TOC-04 | The user can add a table of contents to every note and set its first heading level. Entries must indent by level. | Not in version 1. `[TOC]` in a note still works |
| TOC-05 | Heading-like lines inside code blocks must not appear in a table of contents. | |
| LINK-05 | A target that ends with `/` must open that folder in the notes list. | |
| LINK-06 | `[[note#Heading]]` must open the note and scroll to the heading in view mode. `[[#Heading]]` must scroll to a heading in the current note. | |
| LINK-08 | `[text](#slug)` must scroll to the heading with that slug in the current note. | |
| LINK-11 | A note link to a missing or excluded file must show as invalid. | A tap offers to create the note (Q-06) |
| NFR-06 | The app must open and edit large text files. | |

| Variable | Value |
|---|---|
| `${id}$` | Note ID |
| `${title}$` | Title |
| `${filename}$` | File name |
| `${mdate}$` | Last modified date |
| `${accessed}$` | Open count |
| `${wordcount}$` | Word count |
| `${$<pattern>$}$` | Current date and time in the pattern |

## Design

### Model

`NoteDocumentModel` is a list model in `src/app/`. It takes `noteText` of `Workspace` and gives
one row for each block that the view draws.

- The model flattens the tree. A paragraph inside a list inside a quote is one row, with a list
  depth and a quote depth.
- A list item row has its marker: a bullet, a number or a checkbox with its task state.
- A table is one row. Its cells are a list of lists.
- A row has the first source line of its block.
- A text row gives its inline content as rich text for a `Text` item with `Text.RichText`.
- If a paragraph holds only images, each image is a row of its own. Else an image stays in the
  rich text of its row. The coder decides the details and reports them.
- If the width of an `img` tag is 0 or less, the image shows at its natural width. The parser
  keeps a width such as `-40`, and reads `300px` as 0.
- A soft break is a space. A hard break is a new line.

Rich text rules:

- Escape all text of the note. The only tags in the output are tags that the model writes.
- Bold, italic, strike, superscript, subscript, underline and inline code map to tags of the Qt
  rich text subset.
- Highlight is a `span` with a background color.
- A color sample is a small `span` with that background color, then the hex text.
- A formula is its source in a code style (D6).
- Each link is an `a` tag. The `href` has a scheme of our own for note links, heading links,
  folder links, tags, authors, spoilers and footnotes. Web links keep their URL.
- An invalid note link has its own color (LINK-11).
- A hidden spoiler has the same color for text and background.
- The model takes the colors as properties. QML sets them from `Theme.maps`.

One function gives the monospace font: `QFontDatabase::systemFont(QFontDatabase::FixedFont)`. All
code text uses it. This is the only place to change for a bundled font (D17).

### View

`MarkdownView.qml` is a `ListView` on the model. A `DelegateChooser` selects one delegate for each
row type.

| Delegate | Content |
|---|---|
| Heading | A `Label` with the variant for its level |
| Text | The marker of the row and the rich text. A row can have no marker. Indent by the two depths |
| Code block | Plain text in the monospace font, inside a `Flickable` that scrolls sideways. A tap copies the text and shows a `Toast` |
| Table | A grid of rich text cells with borders. A table that is wider than the view scrolls sideways |
| Image | An `Image` with an asynchronous load. It is never wider than the view. The `width` of an `img` tag applies. If the image does not load, its alt text shows: a map source such as `latlong:` never loads (D8) |
| Rule | A line |
| Math block | The source in a box |
| Contents | The list of headings, with an indent for each level |
| Footnotes | The numbered notes at the end |

The text column has a maximum width of 720 px and is centered. Its margins come from the tokens of
QtUiLib.

### Behavior

| Function | Design |
|---|---|
| Task tap | The row gives its source line. A core function changes `[ ]` to `[x]`, or back, on that line only. The save goes through `NoteStore` with the stamp of the load, on the worker thread of `Workspace` |
| Links | One router takes each `href`. QML declares it by id and gives it the `Workspace`. It uses `LinkResolver`. A note opens, a heading scrolls, a folder shows in the list, an outside link opens with `Qt.openUrlExternally` |
| Missing note | A dialog offers to create the note, in the folder of the open note (Q-06) |
| Link target | A long-press or a right-click on a link opens a menu with the target text, "Open" and "Copy link" |
| Tag and author | The router sends a search request. Phase 6 connects it |
| Find in note | A bar with a field, the match count, previous and next. The model marks the matches with a background color |
| Zoom | A factor from 0.5 to 3. A `PinchHandler`, the standard zoom keys, and the wheel with the Control key change it |
| Inline math | One configuration item turns it off. The model then parses with `InlineMath::Off` |
| Image tap | `Qt.openUrlExternally()` with the URL of the image: a `file:` URL for a file of the repository, the web URL for an online image |
| Image path | From the folder of the note, or from the root for a leading `/`. For a missing file, look in the folder for a name that differs only in letter case |
| PDF target | An `Image` shows the first page, through the image plugin of Qt PDF. A tap opens the file with the system |
| Variables | A core function gives the value of each variable |
| Spoiler | A tap shows the text. A long-press or a right-click copies it |
| Double tap | Sends the request for edit mode. Phase 5 connects it |
| Open count | `Workspace` adds one for each open. A new render of the open note adds nothing |

### Configuration items of this phase

| Item | Values | Default |
|---|---|---|
| Inline math with single dollar signs, in `AppConfiguration` | On or off | On |

### Note pane

The note pane of phase 3 shows plain text. This phase puts `MarkdownView` in its place. The
toolbar of the note pane has the title, the find button, the information button and the button for
the right panel. Its menu has "Show in Finder" (D2). Under 600 px it also has a back button.

### Right panel and information dialog

`RightPanel.qml` has a `TabBar` with three tabs.

| Tab | Model | Behavior |
|---|---|---|
| Outline | The headings of the open note | A tap scrolls the view to the row of the heading |
| Backlinks | A `NoteLinkModel` of the backlinks from `NoteIndex` | A tap opens the note |
| Tags | The tags of the open note | A tap sends a search request |

The panel keeps its tab across a change of the width class.

The information dialog shows words, characters, reading time, the count of backlinks and the note
ID, from `NoteMetadata` and `NoteIndex`. It has the buttons "Rename" and "Delete", with the
actions of phase 3.

## Steps

### Step 15: `MarkdownView`

Tests in `tests/tst_notedocumentmodel.cpp` and `tests/tst_app.cpp`.

| Test | Bug that it catches |
|---|---|
| `noteTextIsEscaped` | `<b>x</b>` inside inline code shows as bold text |
| `imageWithAnUpperCaseExtensionResolves` | `/img/a.PNG` is not found, because the file is `a.png` |
| `longCodeLineDoesNotWidenThePage` | A long code line makes the whole page scroll sideways |
| `nestedItemKeepsItsDepth` | An item of the second level draws at the first level |
| `singleLineBreakShowsAsASpace` | A single line break of the source shows as a new line |
| `negativeImageWidthShowsTheNaturalWidth` | An `img` tag with `width="-40"` hides the image |
| `hiddenSpoilerHasOneColor` | The text of a spoiler is readable before a tap |
| `invalidLinkHasItsOwnColor` | A link to a missing note looks like a valid link |
| `rowKnowsItsSourceLine` | A row after a table has the line of the table |
| `longNoteCreatesOnlyTheVisibleDelegates` | A note of 5,000 blocks creates 5,000 delegates and the app stops |

Look at these by hand, because a test cannot judge them: a PDF target, a wide table, an online
image, and each element of the dialect at 390 px. On the Android emulator, the lead looks at the
emoji of a note.

### Step 16: interactions of the viewer

Tests in `tests/tst_viewer.cpp` and `tests/tst_app.cpp`.

| Test | Bug that it catches |
|---|---|
| `tapOnTheSecondEqualTaskChangesItsLine` | Two tasks have the same text, and a tap on the second changes the first in the file |
| `taskTapAfterAnOutsideChangeMakesAConflictCopy` | A task tap replaces a change that another app made |
| `linkWithAHeadingScrollsToIt` | `[[note#Title]]` opens the note at its top |
| `folderLinkShowsTheFolder` | A target that ends with `/` gives an invalid link |
| `outsideLinkLeavesTheApp` | An `https:` link is looked up as a note |
| `missingNoteLinkOffersToCreate` | A tap on an invalid link does nothing |
| `listValueShowsInAVariable` | `${tags}$` with a list shows nothing |
| `contentsLeavesOutHeadingsInCode` | A `# line` inside a code block shows in `[TOC]` |
| `findStepsThroughAllMatches` | "Next" stops at the last match of the first row |
| `imageTapAsksTheSystemToOpenIt` | A tap on an image does nothing. The test catches the URL with `QDesktopServices::setUrlHandler()` |
| `openCountGoesUpOnceForEachOpen` | Each new render of the open note adds to the count |

### Step 17: right panel and information dialog

Tests in `tests/tst_app.cpp` and `tests/tst_rightpanel.cpp`.

| Test | Bug that it catches |
|---|---|
| `outlineTapScrollsToTheHeading` | A tap on a heading of the outline does nothing |
| `backlinksFollowARename` | After a rename from the dialog, the panel shows the backlinks of the old name |
| `tagsTabShowsTheTagsOfTheOpenNote` | The tab shows all tags of the repository |
| `panelKeepsItsTabAcrossWidthClasses` | A resize from 1280 px to 800 px sets the tab back to the outline |
| `informationShowsTheCountsOfTheNote` | The dialog shows the counts of the note that was open before, or it has no note ID |

## Traps

- `Text.StyledText` has no background color and no superscript. Use `Text.RichText`. It costs more
  for each delegate, so measure the scroll of a long note.
- The rich text engine also reads tags that the note holds. Escape each character of the note
  text.
- A `ListView` with rows of different heights estimates positions. After
  `positionViewAtIndex()`, make sure that the target row is at the top.
- QtUiLib has no token for a code surface. The nearest are `colorBgAlter` and
  `border.colorFillTertiary`.
- The PDF preview needs the file `plugins/imageformats/libqpdf.dylib` of the Qt install. A
  packaged app must ship it. Version 1 does not package. The Android kit has the plugin too.
- A new text for the model resets the list. Keep the view at the same source line across a reset.
  Phase 5 saves often.
- `DelegateChooser` is in `QtQml.Models` from Qt 6.9. Use `import QtQml.Models`.
- On Android, a test program that links `qtzettel_ui` and opens SQLite links `Qt6::Sql` directly,
  as in phase 3. Else its APK has no `qsqlite` plugin.

## Out of scope

- Edit mode. Phase 5.
- Code coloring, formula rendering, maps, emoji aliases and read aloud.
- The search that a tag tap starts. Phase 6.
- Share.

## Report back

- The row types and the roles of `NoteDocumentModel`, and when an image is a row of its own.
- The schemes of the `href` values.
- The scroll measure of a long note with `Text.RichText`, and the time to build the model of the
  note of 5,000 blocks.
- Each difference from this plan, with its reason.
