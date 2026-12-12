# Phase 5: editor

## Goal

After this phase, the user can edit a note. The editor saves by itself and colors the Markdown
source. It has a fixed toolbar. It opens pickers for links, tags, authors and snippets. These are
steps 18 to 21 of the version 1 plan.

## Before you start

- Phases 0 to 3 are merged, and phase 4 is in review. The report of phase 4 is in
  `/Users/nick/.claude/plans/qtzettel-phase-4-report.md`. The facts of phase 4 that this phase
  uses are in this plan.
- The branch `phase-5-editor` starts from the tip of phase 4, in the lane
  `.claude/worktrees/lane-b`. The fixes of phase 4 come from `main`: before each step, run
  `git fetch origin`, and merge `origin/main` if it has new commits, as "How a phase is built" in
  `plans/README.md` says.
- If `external/qtuilib/node_modules` is missing in the lane, run `npm ci --omit=dev` in
  `external/qtuilib` before the first configure.
- Decisions that apply: D1, D15, D16 and D17.
- Mockups: the drawings "Desktop, nota in edit mode", "Telefono, edit mode" and "Dialoghi e stati"
  of the version 1 plan. The section "Mockups" of the plan of phase 3 gives the layout of the panes
  in words.
- `NoteStore` of phase 1 gives the read with a stamp, and the save that makes a conflict copy.
- Phase 4 gives these, in `src/app/`:
  - `Workspace` does all file and database work on its worker thread. `note()` gives the open
    note as a `NoteContent`: `path`, `text`, `file` (the stamp), `metadata`, `openCount`, `links`
    and `images`. `toggleTask(line)` saves a task tap on the worker over the last read, with the
    stamp of that read. `createNote(NewNote)` creates a note.
  - Image paths resolve on the worker during the read of a note. After a save, read the note again,
    so that new images resolve.
  - `NoteDocumentModel` has `rowForLine(line)` and `lineAt(row)`. `MarkdownView` has `topRow`,
    `showLine(line)` and the signal `editRequested`, which nothing connects yet.
  - `LinkRouter` has `activate(href)`. Note links carry the raw target, so the editor can send a
    link to the router as it is.
  - `OpenNote` gives `path`, `noteId`, the counts and `tags` of the open note.
  - `codeFont()` in `codefont.h` is the monospace font function.
  - `AppConfiguration` keeps the configuration items in an INI file. Phase 4 added
    `viewer/inlineMath`.
  - The find bar of view mode in `NotePane.qml`: `findBar`, `findField`, `nextMatchButton`.
  - The rule of `CLAUDE.md` for QML: a QML file calls methods only on the objects that it declares
    by id, and writes the `FINAL` properties of the objects that it gets. A call through a
    property fails the gate.

## Requirements

| ID | Requirement | Note for version 1 |
|---|---|---|
| GEN-02 | The app must save each edit directly to the note file, with no import or export step. | |
| GEN-07 | The user can open two notes side by side. Each window must load and save only its own note. | Not in version 1. One note pane |
| NOTE-02 | Each note must have a view mode and an edit mode. The user can choose the mode in which notes open. | |
| NOTE-03 | A double tap in view mode must switch to edit mode. | `editRequested` of `MarkdownView` |
| NOTE-19 | If another app or a sync changed or deleted the file after edit mode opened it, a save must not overwrite the file. | |
| NOTE-20 | In that case, the app must write the editor text to a conflict copy next to the note. | |
| EDIT-01 | The user can choose the first cursor position in edit mode: the start, the end, the last edit position or nowhere. The default is the last edit position. | |
| EDIT-02 | Edit mode must restore the cursor position and the lock state of each note. | |
| EDIT-03 | After a pause in typing, the app must save the note. The user can set the pause length or turn auto-save off. | Default pause: 2 seconds (Q-28) |
| EDIT-04 | During a screen rotation or a switch to another app, edit mode must keep unsaved text. If the user leaves the app, the app must save the text. | |
| EDIT-05 | Undo and redo must be available. If nothing is left to undo or redo, the matching button must be inactive. | |
| EDIT-06 | The user can turn these on or off: large headings, line numbers, line wrap, keyboard spelling correction, automatic list numbering, Markdown coloring and cursor restore. | Only line wrap and coloring. Large headings and list numbering are always on. No line numbers. The keyboard keeps its own spelling correction. EDIT-01 covers cursor restore |
| EDIT-07 | The user can set the note margins. The user can set line wrap for edit mode and view mode apart. | Not in version 1. The margins come from the tokens of QtUiLib, as in phase 4. Line wrap applies to edit mode only |
| EDIT-08 | The editor must mark lines that end with two spaces, which Markdown reads as a line break. The user can turn this marking off. | The mark is always on |
| EDIT-09 | The editor must color comment syntax. | |
| EDIT-10 | Edit mode must mark invalid frontmatter. | |
| EDIT-11 | The text selection menu must offer bold, italic, underline and highlight. | Underline is `<u>text</u>` (Q-11) |
| EDIT-13 | A long-press on a link in edit mode must open the link. | Also Command-click |
| EDIT-14 | A toolbar button must turn focus mode on or off for the open note. A configuration item must turn it on for all notes. | The button and Escape only. No configuration item. See Q-09 |
| EDIT-15 | The user can change each typing trigger in the table below, give it several aliases separated by spaces, or turn the triggers off. | The triggers are fixed. One switch turns all of them off. No aliases |
| EDIT-16 | If no note matches the typed text in the note picker, the user can create a note with that name. | |
| TB-01 | The toolbar must be a row of buttons at the bottom of edit mode that scrolls sideways. A long-press on a button must show its name. | |
| TB-02 | The user can reorder, hide and remove buttons, and can sort them into groups. Each group has an icon and a column count. | Not in version 1. The groups are fixed in the code |
| TB-03 | The user can change the icon of each built-in button. | Not in version 1 |
| TB-04 | The app must ship 11 Markdown buttons. Each button inserts its markup, or wraps the selected text in it. | The 11 buttons: see the default TB-04 in `README.md` |
| TB-05 | The user can add Markdown buttons with their own markup and icon. | Not in version 1 |
| SNIP-01 | A text snippet is a short name and an expansion. A choice of the name in the snippet picker must insert the expansion at the cursor. | |
| SNIP-02 | An expansion can contain date patterns in double dollar signs and the variable `$uuid$`. At insert time, the app must replace them. | |
| SNIP-03 | The user can add, edit and delete snippets. The app must ship at least one example snippet. | |
| SNIP-04 | A keyboard shortcut must open the snippet list. | |
| LINK-09 | In `[text](path)` links, the app must write each space as `%20`. | |
| LINK-12 | The user can choose the format of inserted note links from the nine formats in the block below. | Three formats: see below |
| LINK-13 | The user can make inserted links always start from the repository root. | |
| LINK-15 | The extract action must create a new note from the selected text. | A link replaces the selection (Q-07) |
| KBD-01 | Each built-in action, headings and text snippets included, must have a hardware keyboard shortcut. | No remapping in version 1 |
| NFR-06 | The app must open and edit large text files. | |

These typed triggers open a picker in edit mode:

| Typed text | Opens |
|---|---|
| `[[` | A picker of notes that inserts a link |
| `#?` | A picker of tags |
| `@?` | A picker of authors |
| `::` | A picker of text snippets |

The three link formats of version 1:

```
[[filename]]
[[filename|title]]
[title](filename.md)
```

Toolbar actions of version 1:

| Group | Actions |
|---|---|
| Markdown | The 11 buttons of TB-04 |
| Headings | Set the current line to a heading of level 1 to 6, or remove the heading. The marker goes at the start of the line |
| Linking | Insert a tag, an author or a note link. Extract the selected text to a new note |
| Link dialog | Insert a link with a text and a target |
| Clipboard and history | Cut, copy, paste, undo and redo |
| Editing state | Lock or unlock editing |
| Blocks and lists | Toggle a blockquote on the selected lines. Insert an ordered or unordered list. Toggle a checkbox. Tick or untick all tasks |
| Find | Find and replace in the note, with regular expressions and an empty replacement |
| Other | Open text snippets, toggle focus mode, insert a table |

Indent and outdent of one or several lines work with Tab and Shift+Tab. They have no button.

These actions of the specification are not in version 1:

- The group "Lines": move, delete and select lines, go to a line number, the line jumps, select a
  paragraph, scroll to the top or the bottom.
- Full screen, wrap and unwrap from the toolbar, and the toolbar configuration.
- Attachments, and image and video downloads.
- Text configuration, sync tags and icons, which the specification does not explain (Q-10).
- The keyboard button, the meta keys row, screen rotation and keep screen on.
- Memo, citations, revisions and emoji.

## Design

| Type | Where | Role |
|---|---|---|
| `EditorController` | `src/app/` | One for the note pane. Loads, saves, keeps the state of the open note |
| `MarkdownHighlighter` | `src/app/` | A `QSyntaxHighlighter` for the Markdown source |
| `TextOps` | `src/core/` | Pure functions: text and selection in, one edit out |
| `TriggerDetector` | `src/core/` | Tells which trigger the last typed characters fire |
| `LinkFormatter` | `src/core/` | Writes a note link in one of the three formats |
| `SnippetStore` | `src/core/` | The snippets, kept as JSON in the app data folder (Q-21) |

### `EditorController`

States: clean, changed, saving, conflict and error.

| Event | Behavior |
|---|---|
| Open | Read the note with its stamp on the worker thread. Put the text in the editor. This does not count as a change |
| Text change | Start the auto-save timer again. The pause is a configuration item |
| Timer | Save a text that changed. Do nothing for a text with no change |
| Leave | Save before each of these: a switch to another note, a switch of repository, a change to view mode, the app in the background, a close of the window |
| Close of the window | Wait for the save before the window closes |
| Save result "conflict copy" | Lock the editor and show the message of the mockup, with the name of the copy. "Open copy" opens the copy for editing. The note stays as the other app left it |
| Outside change with a clean editor | Load the note again and keep the cursor line |
| Outside change with a changed editor | Do nothing. The next save makes the conflict copy |

More rules:

- A save goes through the worker of `Workspace`, as the task tap of phase 4 does.
- A save does not reset the editor text. The undo history stays.
- A note that the user did not change is never written.
- The cursor position and the lock state of each note are in `LocalState`, in a new table.
- The first cursor position is a configuration item: start, end, last edit position, or no focus.
- After a save, the controller tells `NoteIndex` to update the note, and the note is read again,
  so that view mode and the right panel show the saved text.
- During input method composition, do not save and do not fire triggers.

### Editor view

- The editor is a `TextArea` of QtUiLib inside a `Flickable`, with `TextArea.flickable`. The
  `TextArea` of QtUiLib does not scroll by itself.
- The font is `codeFont()` of phase 4.
- Line wrap is a configuration item. With no wrap, the `Flickable` scrolls sideways.
- Automatic list numbering is always on: Enter at the end of a list item starts the next item,
  with the next number or a new checkbox. Enter on an empty item removes its marker.
- The selection menu is a `Menu` of our own. It has bold, italic, underline and highlight, then
  the standard edit actions. The menu `TextEditingMenu` of QtUiLib is not public.
- Focus mode hides the bars, the sidebar, the list and the right panel. The text column is
  centered. The toolbar button and Escape turn it off.
- The find bar of edit mode adds a replace field, a switch for regular expressions, "Replace" and
  "Replace all". "Replace all" is one undo step.
- A switch between view mode and edit mode keeps the first visible source line. `lineAt` and
  `rowForLine` of `NoteDocumentModel` map rows and lines.

### `MarkdownHighlighter`

The highlighter works block by block, with a state for "inside a code block" and "inside
frontmatter".

| Format | Rule |
|---|---|
| Heading | Bold, with a larger size for each level |
| Strong, emphasis, code, link | Their own colors |
| Tag and author | The link color |
| Comment | The secondary text color (EDIT-09) |
| Frontmatter block | The secondary text color. The error line of a broken block gets an error underline (EDIT-10) |
| Two spaces at a line end | A background color on the two spaces (EDIT-08) |
| Code block | No Markdown formats inside it |

The colors are properties. QML sets them from `Theme.maps`. With coloring off, the highlighter
sets no format.

### `TextOps`

Each function takes the text, the selection and its parameters. It returns one edit: a range, the
new text for the range, and the new selection. The controller applies the edit with a
`QTextCursor` inside one edit block, so that each action is one undo step.

Functions:

- Marks: wrap in markup, set or remove a heading, toggle a quote.
- Lists: make a list, continue a list, toggle a checkbox, tick or untick all tasks.
- Lines: indent and outdent.
- Inserts: a table, a link.

"Tick all" must not change text inside a code block.

### Toolbar

- `EditorToolbar.qml` is a horizontal `ListView` of `ToolButton`s at the bottom of the editor.
  Under 600 px it stays above the keyboard.
- A long-press shows the name of the button in a `ToolTip`. With a mouse, a hover shows it.
- A group is one button that opens a grid of its members. The groups and their column counts are
  fixed in the code.
- One table in the code holds each built-in action with its ID, its name, its icon, its group and
  its shortcut. The toolbar, the menus and the shortcuts read this one table.

Shortcuts: use the standard key of the platform for bold, italic, underline, undo, redo, cut,
copy, paste, find, replace, new and zoom. Give each other action a key of your own choice. No two
actions can have the same key.

### Triggers and pickers

- `TriggerDetector` looks at the text before the cursor after each typed character. A paste fires
  nothing.
- The triggers are fixed. One configuration item turns all of them off.
- The picker is a `Popup` at the cursor rectangle. Under 600 px it sits above the toolbar, at the
  full width.
- The text that the user types after the trigger filters the list. Enter takes the current row.
  Escape closes the picker and leaves the typed text.
- The note picker lists notes by title and by file name. With no match, its only row creates a
  note with the typed name, in the folder of the open note.
- `LinkFormatter` writes the link. The format and the root option are configuration items.
- The tag picker inserts `#tag`, or `#two words#` for a tag with a space.
- The snippet picker inserts the expansion. It replaces date patterns and `$uuid$` at that time.
- The app ships one snippet: the name `date` with the expansion `$$yyyy-MM-dd$$`.
- The snippets page lists the snippets, and adds, edits and deletes them.
- Extract: the app asks for a title, creates the note with the selected text, and puts a link in
  place of the selection.
- A long-press or a Command-click on a link in the source sends the link to `LinkRouter` of
  phase 4.

## Steps

### Step 18: editor and save

This step is hard: it adds a table to the stored state of `LocalState`, waits for the worker at a
close of the window, and writes the conflict copy next to a file of the user.

Tests in `tests/tst_editorcontroller.cpp`, `tests/tst_notestore.cpp` and `tests/tst_app.cpp`.

| Test | Bug that it catches |
|---|---|
| `textTypedBeforeACloseIsSaved` | The window closes inside the auto-save pause and the last text is lost |
| `saveAfterASyncChangeMakesAConflictCopy` | A sync changes the open note, and the save replaces the remote version |
| `cleanEditorLoadsAnOutsideChange` | The editor keeps the old text, and the next edit replaces the outside change |
| `switchOfRepositoryKeepsUnsavedText` | A switch of repository with a changed note loses the text |
| `cursorReturnsToTheLastEditPosition` | A note opens again with the cursor at its start |
| `lockStateSurvivesAReopen` | A locked note opens unlocked |
| `autoSaveOffSavesOnLeaveOnly` | With auto-save off, the timer still saves |
| `saveKeepsTheUndoHistory` | After an auto-save, undo does nothing |
| `openWithoutAChangeWritesNothing` | An open and a close change the file time, and the sync sees a change |
| `strayCarriageReturnSurvivesASave` | A CR before a CRLF, as in `a\r\r\nb\r\n`, is lost at the save |

### Step 19: coloring in edit mode

Tests in `tests/tst_markdownhighlighter.cpp` and `tests/tst_app.cpp`.

| Test | Bug that it catches |
|---|---|
| `brokenFrontmatterLineIsMarked` | A broken frontmatter block has no mark |
| `twoTrailingSpacesAreMarked` | A line break of two spaces is not visible |
| `oneTrailingSpaceIsNotMarked` | Each line with one space at its end gets the mark |
| `headingLineInCodeHasNoHeadingFormat` | `# x` inside a code block shows as a large heading |
| `commentHasTheCommentFormat` | `<!-- text -->` looks like normal text |
| `coloringOffRemovesAllFormats` | With coloring off, headings stay bold |

### Step 20: toolbar

Tests in `tests/tst_textops.cpp` and `tests/tst_app.cpp`.

| Test | Bug that it catches |
|---|---|
| `boldWrapsTheSelection` | Bold with a selection inserts empty markup at the cursor |
| `headingReplacesTheOldMarker` | Level 2 on a line that starts with `# ` gives `## # ` |
| `tickAllLeavesCodeBlocksAlone` | "Tick all" changes `- [ ]` inside a code block |
| `indentKeepsTheSelection` | After an indent of three lines, the selection covers one line |
| `eachActionIsOneUndoStep` | One undo after "insert table" removes one character |
| `groupOpensItsMembers` | A button inside a group has no way to be pressed |
| `noTwoActionsShareAKey` | Two actions have the same shortcut and one never runs |

### Step 21: triggers, pickers and links

Tests in `tests/tst_triggerdetector.cpp`, `tests/tst_linkformatter.cpp`,
`tests/tst_snippetstore.cpp` and `tests/tst_app.cpp`.

| Test | Bug that it catches |
|---|---|
| `notePickerOffersToCreateAMissingNote` | With no match, the picker is empty and the user cannot create the note |
| `pastedBracketsOpenNoPicker` | A paste of text with `[[` opens the picker |
| `triggersOffFireNothing` | With triggers off, `[[` still opens the picker |
| `spaceInAPathBecomesPercent20` | A link to `My note.md` in the format `[title](filename.md)` has a space |
| `rootOptionGivesAPathFromTheRoot` | With the root option on, a link is relative to the note |
| `snippetDateIsReplacedAtInsert` | A snippet inserts `$$yyyy$$` as text |
| `uuidIsNewForEachInsert` | Two inserts of `$uuid$` give the same value |
| `extractPutsALinkInPlaceOfTheSelection` | After an extract, the text is in both notes |
| `regexReplaceWithEmptyTextRemovesTheMatches` | A replace with an empty field replaces nothing |
| `escapeLeavesTheTypedText` | Escape in a picker removes the characters that the user typed |

## Traps

- `TextArea` of QtUiLib sets `font.pixelSize` only and has no code for scrolling. It gives no
  selection handles for touch. Handles are a task of the Android version.
- A new value for the `text` property of a `TextArea` clears the undo history. Load the text once
  for each open.
- `QQuickTextDocument::textDocument()` gives the `QTextDocument` for the highlighter.
- `toPlainText()` gives `\n` line ends. `NoteStore` puts the line ending of the file back.
- A larger font for headings changes the height of lines. To keep the first visible line at a
  switch of mode, read the layout of the document. Do not compute positions from a fixed line
  height.
- The gate runs with AddressSanitizer. A result from a worker can arrive after its controller is
  gone. Give each continuation a context object.
- The save at the close of the window must end before the process exits.

## Out of scope

- The second window (GEN-07).
- Toolbar configuration, user buttons and icon changes (TB-02, TB-03, TB-05), and the actions in
  the lists above.
- Line numbers, margins and the switches of EDIT-06 that the table leaves out.
- Aliases of triggers, and the six link formats that version 1 leaves out.
- Remapping of shortcuts.
- Revisions, templates, attachments and memo.
- The selection toolbar of other apps (EDIT-12).

## Report back

- The table of built-in actions with their shortcuts.
- The JSON form of the snippets, and the new table of `LocalState`.
- The time to open a file of 5 MB, as a first number for phase 10.
- Each difference from this plan, with its reason.
- The surface that phase 6 uses: the new public types and their properties, the object names, the
  configuration keys.
