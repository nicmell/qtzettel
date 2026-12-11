# Zettel Notes clean-room functional specification

Spec date: 2026-12-10

This specification states the behavior of Zettel Notes 3.2.1, a Markdown note-taking app for Android. An isolated team can build an independent app with the same functions from it. It contains no source code, text, images or brand assets of the reference app.

## Clean-room basis

The spec records what the reference app does and leaves how to build it to the implementation team. It restates every statement from two public sources in new words. It keeps only the syntax, names and values that a compatible app must read or write.

| Item | Value |
| --- | --- |
| Reference app | Zettel Notes for Android, version 3.2.1 |
| Sources | The public user guide (63 pages) and the release notes (152 versions, 1.0.54 to 3.2.1) |
| Not examined | The app package, its source code, its network traffic and the published plugin library |
| Spec date | 2026-12-10 |
| Word overlap | Outside code and syntax, no run of eight words matches the sources |

The spec leaves out these items on purpose:

- Text, screenshots, videos, icons and logos from the sources.
- The names and color values of the themes, styles and icons that the reference app ships.
- Brand names, package names, web domains and URI schemes. The section on external interfaces lists the ones that affect compatibility, for a decision by the product owner.
- Business items of the developer: donations, paid plugins, beta tests, distribution channels and community links.
- Third-party data that the reference app downloads, such as citation styles and web fonts. The spec names the public source only.

Each requirement has an ID, a statement and a basis code. Every requirement is mandatory for parity with the reference app. A row with two codes combines statements from both sources.

"Must" states an obligation of the app. "The user can" states a capability that the app must give.

| Basis | Meaning |
| --- | --- |
| D | The user guide states the behavior. |
| C | Only the release notes state the behavior. |
| I | The analyst inferred the behavior from the sources. A test on a device must prove it. |

The implementation team works from this spec only. Its members must not open the reference app, its user guide or its release notes. They send each question to the analyst, who answers in writing and adds the answer to this spec.

## Product overview

The app is an Android app for Markdown notes. It keeps every note as a plain-text file in a folder that the user owns. One person uses it on one or more devices, and file sync moves the notes between the devices.

| ID | Requirement | Basis |
| --- | --- | --- |
| GEN-01 | The app must store each note as one plain-text file. Other apps must be able to read and change the same file. | D |
| GEN-02 | The app must save each edit directly to the note file, with no import or export step. | D |
| GEN-03 | All functions must work without a network connection, except sync, downloads, web clipping and plugins that call online services. | D |
| GEN-04 | The app must not need a user account. It must show no ads and must not collect user data. | D |
| GEN-05 | The app must run on Android 8.0 (API level 26) and later. | C |
| GEN-06 | The app must mirror its layout for right-to-left languages. | C |
| GEN-07 | The user can open two notes side by side in split screen or desktop mode. Each window must load and save only its own note. | D |
| GEN-08 | The app must open Markdown, text, XML, JSON and YAML files that a file manager sends to it. | C |
| GEN-09 | The note files are the source of truth. The app must be able to rebuild its search index and caches from the files. | I |
| GEN-10 | On the first start, the app must open an introduction note. A ready repository in private storage must let the user write before adding a folder. | D |
| GEN-11 | An about screen must show the release notes and the credits for translators. | C |
| GEN-12 | After an update, the app must show what changed. The user can turn this announcement off. | C |

The spec covers the app and the visible behavior of its plugins. It does not cover these items:

- Sync with Google Drive, which the reference app removed.
- The separate citation manager app and the donation plugin.
- The internal interface between plugins and the app. The reference interface is a public library that the analyst did not examine.
- Distribution, store listings and the beta program.

## Glossary

The requirements use each of these terms with one meaning only.

| Term | Meaning |
| --- | --- |
| Attachment | A non-note file, such as an image, recording, drawing or PDF, that a note links to. |
| Attribute | A frontmatter property that the left drawer lists for search. |
| Backlink | A link from another note to the current note. |
| Base theme | The light or the dark color scheme of the app. |
| Configuration item | A value that the user can change and that the app keeps. |
| Conflict copy | An extra file that keeps one side of two colliding versions. |
| Daily note | The note for the current date. |
| Deep link | A URI that opens a given note in the app. |
| Deletion guard | A sync rule that stops a sync before it deletes most files. |
| Edit mode | The screen that shows and changes the source text of a note. |
| Editor toolbar | The row of action buttons at the bottom of edit mode. |
| Encrypted repository | A repository in a gocryptfs-encrypted folder. |
| Fleeting note | A new note that the app creates in one step and opens in edit mode. |
| Frontmatter | A YAML block at the start of a note that holds its properties. |
| Markdown style | The colors, sizes and fonts of Markdown elements on screen. |
| Memo | A scratchpad of short entries, apart from the notes. |
| Note | A plain-text file in a repository, with an extension that the app reads. |
| Note ID | A short identifier of a note, from its file name or frontmatter. |
| Note type | A frontmatter value that changes how view mode shows a note. |
| Plugin | A separate Android app that adds actions to the app. |
| Recycle bin | A per-repository store of deleted files, kept for a set number of days. |
| Repository | A root folder of notes that the app manages as one collection. |
| Revision | A stored earlier version of a note. |
| Saved search | A named search query with its filters. |
| Sync | The transfer of changes between a repository and one remote location. |
| Template | Reusable starting text for new notes, with variables. |
| Text snippet | A stored pair of a short name and the longer text that it inserts. |
| View mode | The screen that shows a note rendered. |
| Wiki link | A link to a note in double square brackets. |

## System context

The app reads and writes note files in device storage and syncs each repository with one remote. Android features, helper apps and plugins act on the same files through the app.

```mermaid
flowchart TB
  subgraph Android["Android system"]
    share["Share sheet: send and receive notes"]
    home["Home screen: shortcuts and widgets"]
    notif["Notifications: pinned notes, shade tile"]
    files["Files app: mounted private repositories"]
    keystore["Keystore: biometrics, stored keys"]
  end
  subgraph Storage["Device storage"]
    priv["Private app storage"]
    picked["Folders you pick"]
    gcf["gocryptfs folders"]
    prov["Folders of other apps"]
  end
  app(("The app: notes and folders, edit and view, search, sync, encryption, backup and restore"))
  subgraph Remotes["Sync remotes"]
    git["Git over HTTPS or SSH"]
    dbx["Dropbox"]
    dav["WebDAV, Nextcloud"]
    sftp["SFTP server"]
  end
  subgraph Other["Other apps and services"]
    plugins["Plugins: separate apps, toolbar actions"]
    tasker["Tasker: create, read, list notes"]
    termux["Termux: Pandoc export to DOCX, EPUB"]
    pgp["OpenPGP app: external PGP keys"]
    dl["Downloads: web fonts, citation styles"]
  end
  Android <-->|share, open, unlock| app
  Storage <-->|files| app
  app <-->|sync| Remotes
  app <-->|actions, export, automation| Other
```

## Navigation and notes list

The notes list is the main screen. It lists the notes and subfolders of the current folder. A left drawer moves between collections of notes, and a right drawer serves the open note.

### Notes list

| ID | Requirement | Basis |
| --- | --- | --- |
| NAV-01 | The main screen must list the notes and subfolders of the current folder of the current repository. | D |
| NAV-02 | A breadcrumb bar at the top of the list must show the path of the current folder. | D |
| NAV-03 | The user can tap a folder to open it. The user can rename or delete a folder. | D |
| NAV-04 | The user can move a folder with all its content to another repository. No file must get lost in the move. | C |
| NAV-05 | The user can choose a compact, a normal or a grid layout for the list. | D |
| NAV-06 | Each item must show the note title. The user can show the file name in place of the title, or both. | D |
| NAV-07 | The user can show a preview of the content under the title, and can set its maximum line count and its text size. | D |
| NAV-08 | The preview must use only the first 50 words of a note. A cut preview must end with an ellipsis. | D, C |
| NAV-09 | The user can show an icon for each note type, and can turn the divider between items on or off. | D |
| NAV-10 | The user can set the corner radius, the padding and the text size of the list items. | D |
| NAV-11 | The user can sort notes by title, last edit time, creation time, word count, file name or open count. | D |
| NAV-12 | The user can pull the list down to refresh it. If the user turned on that sync trigger, the pull also starts a sync. | D |
| NAV-13 | A long-press on a note must start multi-selection. Each later tap must add a note to the selection or remove it. | D, I |
| NAV-14 | The user can copy or move the selected notes to another folder or repository, share them, or delete them. | D |
| NAV-15 | A delete from the list must move the notes to the recycle bin of the repository. | D |
| NAV-16 | The user can bookmark or pin a note from the list. Pinned notes must stay at the top of the list. | D, I |
| NAV-17 | The user can change what the add-note button does. | D |
| NAV-18 | After the app creates a note, it must show a short message. The user can turn this message off. | C |
| NAV-19 | The user can let the list also show files with other extensions. | C |
| NAV-20 | On the main screen, the app must close only after a second press of Back. The user can turn off this double press. | C |

### Left drawer

| ID | Requirement | Basis |
| --- | --- | --- |
| NAV-21 | A swipe to the right on the list, or the menu button, must open the left drawer. | D |
| NAV-22 | The left drawer must hold repositories, recent notes, saved searches with match counts, attributes, calendar, gallery, citations, installed plugins and a sync button. | D |
| NAV-23 | The user can choose which sections of the left drawer appear. | D |
| NAV-24 | The attributes section must list tags, authors and each frontmatter property that the user adds to it. A tap on a value must search for it. | D |
| NAV-25 | A long-press on the home button must let the user switch to another repository. | D |

### Right drawer

| ID | Requirement | Basis |
| --- | --- | --- |
| NAV-26 | The right drawer must have four tabs: outline, navigation history, backlinks and tags. It must also open the memo. | D |
| NAV-27 | The outline tab must list the headings of the open note. A tap on a heading must scroll the note to it. | D |
| NAV-28 | The outline must leave out heading-like lines inside code blocks. | C |
| NAV-29 | The navigation tab must list the notes that the user opened, newest first. A long-press must pin or unpin an entry. | D, I |
| NAV-30 | The backlinks tab must list the notes that link to the open note. A tap must open that note. | D |
| NAV-31 | The tags tab must list tags. | D |

## Notes

A note is a plain-text file with a view mode that renders it and an edit mode for its source text. The frontmatter key `note_type` gives five kinds of note their own view mode.

### Create, name and open notes

| ID | Requirement | Basis |
| --- | --- | --- |
| NOTE-01 | The app must treat each file with a supported extension in a repository as a note. | D |
| NOTE-02 | Each note must have a view mode and an edit mode. The user can choose the mode in which notes open. | D |
| NOTE-03 | A double tap in view mode must switch to edit mode. | C |
| NOTE-04 | The add-note flow must ask for a title, and must let the user pick a template and a note type. | D, C |
| NOTE-05 | The app must fill a new note with the default text of the repository, or with the chosen template. | D |
| NOTE-06 | If the user set a default template, the add button must create a fleeting note from it. | D |
| NOTE-07 | If the repository has a date format, the file name of a new note must contain the current date and time in that format. | D |
| NOTE-08 | File names must not contain control characters or the ten characters in the block below. When the user creates or renames a note, the app must replace these characters. | D |
| NOTE-09 | The app must accept in file names the letters of any script, combining marks, emoji and other punctuation, such as `# & ! @ [ ] ( ) , ~`. | D, C |
| NOTE-10 | When the app replaces characters in the file name, the title on screen must keep the characters that the user typed. | I |
| NOTE-11 | When the user renames a note and leaves out the extension, the app must keep the old extension. | I |
| NOTE-12 | The app must count how often the user opens each note. Sorting, shortcuts and a body variable use this count. | D |

```
/ \ < > : " | ? * %
```

### Creation date

| ID | Requirement | Basis |
| --- | --- | --- |
| NOTE-13 | The notes list must show a creation date from the file name or from the frontmatter key `date`. Without either, it must show the last modified time of the file. | D |
| NOTE-14 | A `date` value must have at least 6 digits in the pattern `yyyyMMddHHmmss`. The app must ignore values in other formats, such as `2026-03-05 09:15`. | D |
| NOTE-15 | The user can set the display format of dates in the notes list, the gallery and the recycle bin. | D |

### Note information

| ID | Requirement | Basis |
| --- | --- | --- |
| NOTE-16 | The note information dialog must show the word count, character count, reading time and backlinks of the note. | D |
| NOTE-17 | From the dialog, the user can rename, delete and share the note. | D |
| NOTE-18 | A long-press on the title in the dialog must show the note ID. | D |

### Save conflicts

| ID | Requirement | Basis |
| --- | --- | --- |
| NOTE-19 | If another app or a sync changed or deleted the file after edit mode opened it, a save must not overwrite the file. | D |
| NOTE-20 | In that case, the app must write the editor text to a conflict copy next to the note, with a name such as `Ideas (conflict 2026-03-05 091500).md`. | D |

### Note types

| ID | Requirement | Basis |
| --- | --- | --- |
| TYPE-01 | The key `note_type` must accept `task`, `drawing`, `audio`, `bookmark` and `log`. Edit mode must stay the same for every type. | D |
| TYPE-02 | A task note must show each Markdown task of the note as a list item with a checkbox. | D |
| TYPE-03 | In a task note, the user can tick, untick and add tasks. The user can reorder tasks by drag, and rename or delete a task by swipe. | D |
| TYPE-04 | After a tick, the app must offer an undo. A completed task must fade. | D, C |
| TYPE-05 | The user can show or hide completed tasks, strike them through, delete them on tick, and show each task on one line. | D |
| TYPE-06 | Task items must also accept `*` as the list marker. Links inside task items must open on tap. | C |
| TYPE-07 | A change in edit mode must show in the task view at once. | I |
| TYPE-08 | A drawing note must show all its drawings. A floating button must open a drawing canvas. | D |
| TYPE-09 | The canvas must offer colors, brush sizes, undo and redo. A long-press on the color button must open the brush size. | D, C |
| TYPE-10 | The app must save each drawing as a PNG attachment that the note links to. | D, I |
| TYPE-11 | An audio note must work as a voice recorder that collects several recordings in one note. | D |
| TYPE-12 | The user can set the bit rate, channel count, sample rate, file format and file name of recordings. | D |
| TYPE-13 | Recording must continue while the app is in the background, with no fixed limit on length. | C |
| TYPE-14 | The user can reorder recordings by drag and act on a recording by swipe. A built-in player must play the recordings. | C, D |
| TYPE-15 | A bookmark note keeps its target in the key `url`. A tap on the note in the list must open that URL in the browser. | D |
| TYPE-16 | Each time edit mode opens a log note, the app must add a line with the current date and time. | D |
| TYPE-17 | The new log line must go at the end by default. The user can put new lines at the start instead. | D |
| TYPE-18 | The user can set the date pattern of log lines, with literal text in single quotes, such as `'Entry 'yyyy-MM-dd HH:mm`. | D |

### Attachments

| ID | Requirement | Basis |
| --- | --- | --- |
| ATT-01 | The app must name a new attachment from a prefix for its kind and a suffix pattern that the user sets. | D |
| ATT-02 | The suffix pattern must accept a date pattern in double dollar signs and the variables `$id$`, `$title$` and `$filename$`. | D |
| ATT-03 | The app must store new attachments in the attachment folder of the repository. | D |
| ATT-04 | Inserted attachment links must use the shortest relative path by default. The user can switch to paths from the repository root. | C |

For example, the suffix `$$-yyyy-MM-dd$$` gives a drawing from 5 March 2026 the name `Drawing-2026-03-05.png`.

### Memo

| ID | Requirement | Basis |
| --- | --- | --- |
| MEMO-01 | The app must keep one memo: a scratchpad of short entries, apart from the notes. | D |
| MEMO-02 | The user can open the memo from a home-screen widget, the right drawer and an editor toolbar button. | D |
| MEMO-03 | A long-press on the memo button must append text to the memo while the current note stays open. | D |
| MEMO-04 | Text that another app shares can go to the memo. | D |
| MEMO-05 | A long-press on an entry must pin or unpin it. | D |
| MEMO-06 | The user can export the memo entries to a file and import them, for example on another device. | D |

### Revisions

| ID | Requirement | Basis |
| --- | --- | --- |
| REV-01 | The app must record each saved change of a note as a patch, so that earlier versions stay available. | D |
| REV-02 | From edit mode, the user can list the revisions of a note, view one and restore it. | D |
| REV-03 | The revisions of an encrypted note must be encrypted too. | D |
| REV-04 | The user can turn revisions off. | C |

## Editor and viewer

Edit mode shows the source text with a configurable toolbar at the bottom. View mode renders the Markdown dialect in the table at the end of this section.

### Editing

| ID | Requirement | Basis |
| --- | --- | --- |
| EDIT-01 | The user can choose the first cursor position in edit mode: the start, the end, the last edit position or nowhere. The default is the last edit position. | D |
| EDIT-02 | Edit mode must restore the cursor position and the lock state of each note. | C |
| EDIT-03 | After a pause in typing, the app must save the note. The user can set the pause length or turn auto-save off. | D |
| EDIT-04 | During a screen rotation or a switch to another app, edit mode must keep unsaved text. If the user leaves the app, the app must save the text. | I |
| EDIT-05 | Undo and redo must be available. If nothing is left to undo or redo, the matching button must be inactive. | D, C |
| EDIT-06 | The user can turn these on or off: large headings, line numbers, line wrap, keyboard spelling correction, automatic list numbering, Markdown coloring and cursor restore. | D, C |
| EDIT-07 | The user can set the note margins. The user can set line wrap for edit mode and view mode apart. | D, C |
| EDIT-08 | The editor must mark lines that end with two spaces, which Markdown reads as a line break. The user can turn this marking off. | D |
| EDIT-09 | The editor must color comment syntax. | C |
| EDIT-10 | Edit mode must mark invalid frontmatter. | D |
| EDIT-11 | The text selection menu must offer bold, italic, underline and highlight. | D |
| EDIT-12 | The user can replace the system selection toolbar with a toolbar of the app. That toolbar must also list the text actions of other apps, such as translation. | D |
| EDIT-13 | A long-press on a link in edit mode must open the link. | D |
| EDIT-14 | A toolbar button must turn focus mode on or off for the open note. A configuration item must turn it on for all notes. | D |
| EDIT-15 | The user can change each typing trigger in the table below, give it several aliases separated by spaces, or turn the triggers off. | D |
| EDIT-16 | If no note matches the typed text in the note picker, the user can create a note with that name. | C |

These typed triggers open a picker in edit mode:

| Typed text | Opens | Basis |
| --- | --- | --- |
| `[[` | A picker of notes that inserts a link | D |
| `#?` | A picker of tags | D |
| `@?` | A picker of authors | D |
| `:?` or `::` | A picker of text snippets | D |

### Editor toolbar

| ID | Requirement | Basis |
| --- | --- | --- |
| TB-01 | The toolbar must be a row of buttons at the bottom of edit mode that scrolls sideways. A long-press on a button must show its name. | D |
| TB-02 | The user can reorder, hide and remove buttons, and can sort them into groups. Each group has an icon and a column count. | D |
| TB-03 | The user can change the icon of each built-in button. | D |
| TB-04 | The app must ship 11 Markdown buttons. Each button inserts its markup, or wraps the selected text in it. | D |
| TB-05 | The user can add Markdown buttons with their own markup and icon. | D |
| TB-06 | Backups must include the toolbar layout. | D |

The toolbar must offer these built-in actions:

| Group | Actions | Basis |
| --- | --- | --- |
| Headings | Set the current line to a heading of level 1 to 6, or remove the heading. The marker goes at the start of the line. | D |
| Linking | Insert a tag, an author or a note link. Extract the selected text to a new note. | D |
| Attachments | Insert a link, an audio recording, a drawing, a camera photo, a file from storage or a media file from the gallery. | D |
| Link dialog | Download a linked image. Insert a video link without formatting. | D, C |
| Clipboard and history | Cut, copy, paste, undo and redo. | D |
| Editing state | Lock or unlock editing, wrap or unwrap lines, text configuration, select paragraph, show or hide the keyboard, full screen. | D |
| Lines | Indent or outdent one or several lines, select lines, delete lines, move a line up or down, go to the previous or next line. | D, C |
| Line jumps | A long-press on previous line or next line moves the cursor to the start or the end of the file. | D |
| Blocks and lists | Toggle a blockquote on the selected lines. Insert an ordered or unordered list. Toggle a checkbox. Tick or untick all tasks. | D |
| Navigation | Go to a line number, scroll to the top or bottom, rotate the screen. | D |
| Find | Find and replace in the note, with regular expressions and an empty replacement. | D |
| Media | Download the online images of the note to local files. | D |
| Keyboard | Show a row of meta keys, such as Ctrl and the arrows, for shortcuts on touch screens. | D |
| Sync | Clean the sync tags in the note. | D |
| Memo | Open the memo. A long-press adds text to the memo. | D |
| Screen | Keep the screen on for 5, 10 or 30 minutes. A tap starts the timer and a long-press stops it. | D |
| Citations | Insert a citation. A long-press builds the bibliography. | D |
| Other | Insert an icon, open the revisions, open text snippets, insert an emoji, toggle focus mode, insert a table, open the toolbar configuration. | D |

### Text snippets

| ID | Requirement | Basis |
| --- | --- | --- |
| SNIP-01 | A text snippet is a short name and an expansion. A choice of the name in the snippet picker must insert the expansion at the cursor. | D |
| SNIP-02 | An expansion can contain date patterns in double dollar signs and the variable `$uuid$`. At insert time, the app must replace them. | D, I |
| SNIP-03 | The user can add, edit and delete snippets. The app must ship at least one example snippet. | D, I |
| SNIP-04 | A keyboard shortcut must open the snippet list. | D |

### View mode

| ID | Requirement | Basis |
| --- | --- | --- |
| VIEW-01 | View mode must render CommonMark 0.30 with the extensions in the dialect table below. | D |
| VIEW-02 | A tap on a task checkbox must tick or untick the task and save the file. | D, I |
| VIEW-03 | A tap on a code block must copy its content. Long code lines must scroll sideways. | D, C |
| VIEW-04 | Code blocks that name a language must get syntax coloring, shell languages included. The user can turn coloring off or choose a dark code theme. | D, C |
| VIEW-05 | A long-press on a link must show its target. Links in tasks and tables must open on tap. | D, C |
| VIEW-06 | Web links must open in a browser tab inside the app. Links to other files must open in the matching Android app. | C, D |
| VIEW-07 | The user can search text in the open note and step to the previous or next match. | D |
| VIEW-08 | The user can zoom with two fingers, or turn zoom off. | C |
| VIEW-09 | A long-press on text must offer to read it aloud. | C |
| VIEW-10 | The user can choose the effect of a single line break in the source: a new line or a space. | C |
| VIEW-11 | The user can turn off inline math with single dollar signs, which clashes with prices. The user can set the text size of formulas. | D, C |
| VIEW-12 | A tap on an image must open a viewer with all images of the note. The user can open an image in another app. | D |
| VIEW-13 | Online images must open in a web view inside the app. | D |
| VIEW-14 | An image path must resolve from the folder of the note. A path that starts with `/` must resolve from the repository root. Image extensions must match in any letter case. | D, C |
| VIEW-15 | Emoji aliases must follow a public emoji data set with GitHub-style aliases, such as `:smile:`. The emoji button must insert the alias. | D, I |

### Markdown dialect

View mode must support this dialect. Edit mode shows the same text without rendering.

| Element | Source syntax | Result in view mode | Basis |
| --- | --- | --- | --- |
| Bold | `**text**` or `__text__` | Bold text | D |
| Italic | `*text*` or `_text_` | Italic text | D |
| Strikethrough | `~~text~~` | Struck text | D |
| Superscript | `^text^` | Raised text | D |
| Subscript | `~text~` | Lowered text | D |
| Highlight | `==text==` | Marked text | D |
| Spoiler | `>!text!<` | Hidden text. A tap shows it and a long-press copies it. | D |
| Heading | 1 to 6 `#` signs at the start of a line | Heading of that level | D |
| Inline code | Text in single backticks | Code text | D |
| Code block | Text between two lines of three backticks, with an optional language name | Code block | D |
| Link | `[text](target)` or `<target>` | Link | D |
| List | `- item` or `1. item` | Bullet or numbered list | D |
| Blockquote | `>` at the start of a line | Quote | D |
| Task | `- [ ] text`, or `x` or `X` in the brackets for a done task | Checkbox item. The brackets must come first after the list marker. | D |
| Task state | `[-]`, `[!]`, `[?]` or `[>]` in place of `[ ]` | Cancelled, important, more information or scheduled task | D |
| Rule | `---`, `***` or `___` alone on a line | Horizontal rule | D |
| Comment | `[comment]: text` or `%%text%%` | Nothing | D |
| Table | Pipe table | Table | D |
| Image | `![alt](path)` or `![[file]]` | Image. A PDF target shows a preview. | D |
| Footnote | `text[^id]` and a line `[^id]: note` | Numbered footnote | D |
| Math | `$formula$` inline, or `$$` lines around a block | Rendered formula | D |
| Contents | `[TOC]` | Table of contents | D |
| Map | `![map](latlong:LAT,LONG)` | Map image of the place | D |
| Color | A hex value such as `#3A7BD5` | Color sample | D |
| Emoji | `:alias:` | Emoji | D |
| Tag and author | `#tag` and `@name` | Links that start a search | D |
| Note link | `[[target]]` | Link to a note | D |
| Variable | `${key}$` | Value of a frontmatter key | D |

View mode must also render the HTML tags in the block below. An `img` tag can set the image width.

```
a b blockquote center cite code del details summary dfn em
h1 h2 h3 h4 h5 h6 i img ins kbd mark ol pre s spoiler strike
strong sub sup u ul
```

## Linking and metadata

Notes link to each other by path, file name, note ID or heading. Tags, authors and other properties live in the text or in the frontmatter.

### Note links

| ID | Requirement | Basis |
| --- | --- | --- |
| LINK-01 | A wiki link `[[target]]` must open the target note. The target can include or leave out the file extension. A label can follow a vertical bar. | D |
| LINK-02 | A target that starts with `/` must resolve from the repository root. Other targets, such as `../file.md`, must resolve from the folder of the note. | D |
| LINK-03 | A target equal to a note ID must open that note. | D |
| LINK-04 | In an Org-roam link `[[id:<ID>][Title]]`, the ID must open the note with that ID. | D |
| LINK-05 | A target that ends with `/` must open that folder in the notes list. | D |
| LINK-06 | `[[note#Heading]]` must open the note and scroll to the heading in view mode. `[[#Heading]]` must scroll to a heading in the current note. | D |
| LINK-07 | A heading reference must match the heading text or its slug. A slug is the heading in lowercase, with a hyphen for each space or other non-alphanumeric character. | D, I |
| LINK-08 | `[text](#slug)` must scroll to the heading with that slug in the current note. | D |
| LINK-09 | In `[text](path)` links, the app must write each space as `%20`. It must also resolve targets with percent-encoded or HTML-escaped characters. | D, C |
| LINK-10 | Links with a URI scheme, such as `https:` or `obsidian:`, must open outside the app. They must not count as note links. | I |
| LINK-11 | A note link to a missing or excluded file must show as invalid. | D, I |
| LINK-12 | The user can choose the format of inserted note links from the nine formats in the block below. | D |
| LINK-13 | The user can make inserted links always start from the repository root. | D |
| LINK-14 | The backlinks of a note must list each note with a link that resolves to it, and no other note. | D, I |
| LINK-15 | The extract action must create a new note from the selected text. | D |

```
[[filename]]
[[filename.md]]
[[filename|title]]
[[filename.md|title]]
[[date]]
[[date]] title
[title](filename)
[title](filename.md)
[Title](../Filename.md)
```

In the two `date` formats, the link holds the note ID (basis I).

### Tags and authors

| ID | Requirement | Basis |
| --- | --- | --- |
| TAG-01 | A `#` followed by a tag must mark a tag in the text. A tag can contain letters, digits, `_`, `-` and `/`. | D |
| TAG-02 | In the text, a tag with spaces must stand between two `#` signs, such as `#reading list#`. | D |
| TAG-03 | The frontmatter keys `tags`, `tag` and `keywords` must hold tags. Their values can contain spaces and commas. | D |
| TAG-04 | A `/` in a tag must make a hierarchy, such as `#travel/italy`. | D |
| TAG-05 | Tags must match in any letter case. The app must show each tag in the letter case of its first occurrence. | D |
| TAG-06 | A backslash before `#` or `@` must stop the text from becoming a tag or an author. | D |
| TAG-07 | The app must not read tags, authors or emoji aliases inside code. | C |
| TAG-08 | An `@` followed by a name must mark an author in the text. The frontmatter keys `author` and `authors` must hold authors. | D |
| TAG-09 | A tap on a tag in a note must search for that tag. | D |
| TAG-10 | A tags screen must list all tags of the repository. | D |

### Frontmatter

| ID | Requirement | Basis |
| --- | --- | --- |
| FM-01 | Frontmatter must be the first block of the file, between two lines of `---`. | D |
| FM-02 | The app must read frontmatter with LF or CRLF line endings. | C |
| FM-03 | The app must open a note with empty or broken frontmatter. Edit mode must mark the error. | I |
| FM-04 | In Org files, an `:ID:` line in a `:PROPERTIES:` drawer must set the note ID. | D |
| FM-05 | In view mode, `${key}$` in the body must show the value of that frontmatter key. The file text must not change. | D |
| FM-06 | A list value must also work in `${key}$`. | C |
| FM-07 | The built-in body variables in the table below must work in view mode. | D |
| FM-08 | The user can turn variable replacement off. | D |

The app must read these frontmatter keys:

| Key | Meaning | Basis |
| --- | --- | --- |
| `title` | Title of the note, for the title sources that use it | D |
| `tags`, `tag`, `keywords` | Tags | D |
| `author`, `authors` | Authors | D |
| `source`, `url` | One source URL or a list of them | D |
| `bookmark`, `pin`, `star` | Marks the note as important. `bookmark: true` bookmarks it. | D |
| `id`, `uid` | Note ID. The value must match the ID pattern of the repository. | D |
| `date` | Creation date, at least 6 digits of `yyyyMMddHHmmss` | D |
| `note_type` | Note type | D |
| `url` in a bookmark note | Target of the bookmark | D |

These built-in body variables must work:

| Variable | Value | Basis |
| --- | --- | --- |
| `${id}$` | Note ID | D |
| `${title}$` | Title | D |
| `${filename}$` | File name | D |
| `${mdate}$` | Last modified date | D |
| `${accessed}$` | Open count | D |
| `${wordcount}$` | Word count | D |
| `${$<pattern>$}$` | Current date and time in the pattern | D |

### Table of contents

| ID | Requirement | Basis |
| --- | --- | --- |
| TOC-01 | In view mode, `[TOC]` anywhere in a note must show a table of contents of its headings at that place. | D |
| TOC-02 | `[TOC:min=1,max=2,symbol=dot]` must limit the heading levels and set the bullet symbol. | D |
| TOC-03 | The symbol names must include `arrow`, `check`, `circle`, `dash`, `diamond`, `dot`, `dot_large`, `square`, `star` and `triangle`. | D |
| TOC-04 | The user can add a table of contents to every note and set its first heading level. Entries must indent by level. | D, C |
| TOC-05 | Heading-like lines inside code blocks must not appear in a table of contents. | C |

## Templates

A template gives a new note its first content. The app replaces the variables of the template at the moment it creates the note.

| ID | Requirement | Basis |
| --- | --- | --- |
| TPL-01 | The user can create, edit and delete templates. | D, I |
| TPL-02 | The user can set one template as the default. The app must apply it to each fleeting note from the add button. | D |
| TPL-03 | The template editor must list the supported variables. | C |
| TPL-04 | The user can turn a note into a template. | D |
| TPL-05 | Templates and Markdown styles must export together to one file and import back from it. | D |
| TPL-06 | For each custom variable, the app must ask the user for one value. It must then replace every occurrence of the variable with that value. | D |
| TPL-07 | A note from a template must get the default text of the repository only through `$default-text$`. | D |
| TPL-08 | If the template and the default text both set the same frontmatter key, the app must keep both lines as they are. | I |

The app must replace these variables at creation:

| Variable | Value | Basis |
| --- | --- | --- |
| `$id$` | Note ID | D |
| `$title$` | Note title | D |
| `$filename$` | File name | D |
| `$$<pattern>$$` | Current date and time in the date pattern | D |
| `$uuid$` | A random UUID | D |
| `$default-text$` | Default text of the repository | D |
| `$<name>$` with any other name | A value that the user types | D |

The section on external interfaces defines the date patterns.

## Search and organization

A full-text index of all notes lets search answer at once. Saved searches, a calendar, a media gallery and a citation browser give more ways into the notes.

### Search

| ID | Requirement | Basis |
| --- | --- | --- |
| SRCH-01 | The app must keep a full-text index of the note contents of each repository. | D |
| SRCH-02 | After the user presses Enter, the search must start. | D |
| SRCH-03 | Search must match words, not exact text. It must also find close variants of a word. | D |
| SRCH-04 | Query terms can contain `#`, `@`, `_`, `-` and `/`, so that the user can search for tags, authors and paths. | D |
| SRCH-05 | In the notes list, each further tag search must narrow the current results. | D |
| SRCH-06 | The user can limit search to the current folder. | D |
| SRCH-07 | The user can sort results by date, title, word count, last modified time, open count or file name. Filter chips must narrow the results. | D |
| SRCH-08 | The index must update after each save and each sync, and after an external request for a rescan. | D, I |
| SRCH-09 | The user can search by attribute from the left drawer. | D |

The query syntax must work as follows:

| Query | Finds notes that contain | Basis |
| --- | --- | --- |
| `alpha beta` | Both words | D |
| `alpha OR beta` | Either word | D |
| `alpha -beta` | `alpha` but not `beta`. An excluded term needs a normal term before it. | D |
| `alph*` | A word that starts with `alph` | D |
| `#tag` | The tag | D |

### Saved searches

| ID | Requirement | Basis |
| --- | --- | --- |
| SAVE-01 | The user can save a query with a name, an icon and a filter. | D |
| SAVE-02 | The left drawer must list the saved searches with their match counts. A tap must run the search. | D |
| SAVE-03 | The user can edit and delete saved searches. | D, I |
| SAVE-04 | A long-press on a tag on the tags screen must save the tag as a search. | D |
| SAVE-05 | Backups must include the saved searches. | D |

### Calendar

| ID | Requirement | Basis |
| --- | --- | --- |
| CAL-01 | A calendar view must mark each date with created or modified notes. More notes on a date must give a stronger mark. | D, C |
| CAL-02 | A tap on a date must list the notes created on that date. | D |
| CAL-03 | A long-press on a date must create a note for that date, named with the date format of the repository. | D, C |

### Gallery

| ID | Requirement | Basis |
| --- | --- | --- |
| GAL-01 | The gallery must list the media files of the repository, such as images, PDFs and other attachments. Filter chips must limit the list by file type. | D |
| GAL-02 | A long-press on a file must offer rename, copy link, show the notes that use it, and delete. | D |
| GAL-03 | The long-press menu must also open the file in the system file manager and create a launcher shortcut to it. | D |
| GAL-04 | The user can show only the media that no note links to. | D |
| GAL-05 | The gallery must include an image editor. The user can open an image in another app. | D |
| GAL-06 | Animated GIF images must play in view mode. A built-in player must play audio attachments. | D |
| GAL-07 | A paste of an image from the clipboard into edit mode must save the image as an attachment and insert a link to it. | D, I |
| GAL-08 | The user can let the gallery include media in hidden folders. | C |

### Citations

| ID | Requirement | Basis |
| --- | --- | --- |
| CITE-01 | Each repository can name one citation file in BibTeX (`.bib`) or CSL JSON (`.json`) format, which the user picks from storage. | D |
| CITE-02 | A citations screen must list the entries of the file. It must show keywords as chips and open the URL or the file of an entry. | D, C |
| CITE-03 | The citation button must insert a reference to an entry in the form `@{citekey}`. A long-press must build a bibliography of the cited entries. | D, C |
| CITE-04 | The user can download citation styles from a list of more than 2,500 public CSL styles, and pick the style of the bibliography. | D |

## Repositories

A repository is a root folder with one collection of notes. The user can keep several repositories and switch between them at any time.

| ID | Requirement | Basis |
| --- | --- | --- |
| REPO-01 | The app must offer four kinds of storage for a new repository. They are a folder that the user picks, a private folder, a Git clone and an encrypted folder. | D |
| REPO-02 | A long-press on the add button must create a repository in private storage at once. | D |
| REPO-03 | The app must read every supported file in the repository folder and its subfolders. It must write edits back to the same files. | D |
| REPO-04 | The app must read and write repositories that another app provides through the system document picker, encrypted volumes included. | C |
| REPO-05 | The user can switch repository from the left drawer, hide repositories and sort the repository list. | D |
| REPO-06 | At start, the app must open a repository that the user chose, or the last opened note, as the user sets. | D |
| REPO-07 | The app must accept these note extensions: `md`, `org`, `txt`, `text`, `mkd`, `mdwn`, `mdown`, `mdtxt`, `mdtext` and `markdown`. | D |
| REPO-08 | The default title source must use the frontmatter title, else the first heading, else the file name. | D |
| REPO-09 | A first heading can be a `#` heading or a line underlined with `===`. The first-line source must use the first line in any form. | D |
| REPO-10 | The user can import notes from the HTML export of the StyleNote app. | D |
| REPO-11 | The Android entry to manage the storage of the app must open a storage manager. It must list private repositories, the default folder, the cache, fonts and database files by size. | D |
| REPO-12 | A tap on a file in the storage manager must share it. | C |

Each repository must have these properties:

| Property | Behavior | Basis |
| --- | --- | --- |
| Title | Must be unique. Can change later and can contain spaces and dots. | D, C |
| Icon | Appears in the left drawer and in the list of repositories | D |
| Default text | Text for new notes, with the variables `$title$`, `$id$`, `$filename$` and `$$<pattern>$$`. The first value holds only the title. | D, C |
| Date format | A date pattern. New note names get the current date and time in it. | D |
| Citation file | A BibTeX or CSL JSON file | D |
| File extension | The extension of new notes | D |
| Title source | Default, frontmatter, first heading, file name or first line | D |
| Attachment folder | The repository root, the folder of the note, a fixed subfolder that starts with `/`, or a subfolder inside the folder of the note | D |
| Encryption | The note encryption method | D |
| Sync | The sync method and its configuration | D |

### Additional properties

| ID | Requirement | Basis |
| --- | --- | --- |
| REPO-13 | Each repository must have four more properties: `uid_regex`, `mount`, `excluded_paths` and `excluded_tags`. The app must store them in its configuration folder, under the path of the repository. | D |
| REPO-14 | `uid_regex` is a regular expression. Its match in the file name must become the note ID. | D |
| REPO-15 | If `mount` is on, the system Files app must show the private repository through a document provider. | D |
| REPO-16 | The user can turn mounting off for all repositories. A hidden repository must not mount. | D |
| REPO-17 | `excluded_paths` is a comma-separated list of path patterns. Files and folders that match must not appear in the notes list. | D |
| REPO-18 | The tags of excluded files must not appear in the attributes, and their backlinks must not appear in the lists. Links to excluded files must show as invalid. | D |
| REPO-19 | `excluded_tags` is a comma-separated list of tags that the app must ignore in the repository. | D |
| REPO-20 | Sync must carry the configuration folder to the other devices. | C |

For example, with `uid_regex` set to `^\d{8}`, the file `20260305 Budget.md` gets the ID `20260305`.

The patterns of `excluded_paths` follow these rules:

- Each pattern starts with `/` at the repository root and uses `/` as the separator.
- A pattern that ends with `/` matches a folder and all its content.
- `*` matches any run of characters, and `?` matches exactly one character.
- Names can contain spaces, and a pattern can stand in quotes (basis C).

Example: `excluded_paths = /archive/,/*.tmp,/draft-?.md`

## Synchronization

Each repository can sync with one remote location over Git, Dropbox, WebDAV or SFTP. The app keeps a copy in place of a silent overwrite, and it stops a sync before it deletes most files.

### Triggers and modes

| ID | Requirement | Basis |
| --- | --- | --- |
| SYNC-01 | Each repository can use one sync method: Git, Dropbox, WebDAV or SFTP. | D, I |
| SYNC-02 | The user can sync a subfolder of the remote location in place of its root. | D |
| SYNC-03 | The user can turn on each of these sync triggers: a schedule, app start, note save and pull-to-refresh. | D |
| SYNC-04 | A button in the left drawer must start a sync by hand. Launcher shortcuts must start a download-only or an upload-only sync. | D |
| SYNC-05 | The schedule intervals must be 5, 10, 15 and 30 minutes, and 1, 3, 6, 12 and 24 hours. | D |
| SYNC-06 | The user can add conditions to scheduled sync: device on charge, Wi-Fi in use, or battery level above a set value. | D |
| SYNC-07 | The user can limit sync to periods with the app in the background. | D |
| SYNC-08 | Each repository can override the global sync configuration. | D |
| SYNC-09 | Background work must show a notification. The user can turn these notifications off. | C |
| SYNC-10 | The app must log each sync action with its path, such as each download. The user can read the log. | D |
| SYNC-11 | After a sync, the app must rescan the downloaded files in the background and update the notes list. | D |

### Conflicts and deletions

| ID | Requirement | Basis |
| --- | --- | --- |
| SYNC-12 | A conflict rule must apply to all methods: automatic (the default), local side wins, or remote side wins. | D |
| SYNC-13 | Under the automatic rule, Dropbox, WebDAV and SFTP must use a merge strategy: merge both sides (the default), older change wins, or newer change wins. | D |
| SYNC-14 | Encrypted notes must never merge line by line. Under the automatic rule, the newer file must stay, and the other file must become an encrypted conflict copy. | D |
| SYNC-15 | Under a local-wins or remote-wins rule, an encrypted note must take that side. | D |
| SYNC-16 | An encrypted repository must sync only its encrypted files. If both sides changed the same file, the newer version must win. | D |
| SYNC-17 | If a sync is about to delete most files of a repository, it must stop. Files that a sync deletes must go to a sync-trash folder. | C |

### Git

| ID | Requirement | Basis |
| --- | --- | --- |
| GIT-01 | Git sync must work only for repositories in private storage. | D |
| GIT-02 | The Git setup must ask for the remote URL, in HTTPS form or in the SSH form `user@host:/path`. | D |
| GIT-03 | The setup must also ask for the branch, the committer name and email, the commit message, the user name, and a password or token. | D |
| GIT-04 | If the user gives no branch, the app must use the default branch of the remote. | D |
| GIT-05 | The commit message can contain date patterns. | D |
| GIT-06 | For SSH, the user can pick a key from the key manager or paste a private key, with its passphrase. | D |
| GIT-07 | A Git sync must commit the local changes and rebase them on the remote changes. If the rebase fails, it must merge instead. Then it must push. | D |
| GIT-08 | If a conflict cannot merge, the local side must win by default. The conflict rule can change this. | D |
| GIT-09 | If the folder lacks more than half of the tracked files, and at least 10 of them, the sync must stop. It must not commit or push. | D |
| GIT-10 | The user can edit `.gitignore`, list the commits of all branches, and reset the repository. | D |
| GIT-11 | Git sync must trust the system CA certificates and the CA certificates that the user installed. | D |

### Dropbox, WebDAV and SFTP

| ID | Requirement | Basis |
| --- | --- | --- |
| DBX-01 | Dropbox sync must start with a sign-in to Dropbox. The user can then pick any folder of the account. | D, C |
| DAV-01 | WebDAV sync must ask for a URL, a user name and a password. A subfolder in the URL must limit the sync to that subfolder. | D |
| DAV-02 | The user can trust a private or self-signed certificate. | D |
| DAV-03 | WebDAV sync must skip files and folders with a name that starts with a dot. | D |
| DAV-04 | A Nextcloud server must work with a URL of the form `https://SERVER/remote.php/dav/files/USER/FOLDER/`. | D |
| SFTP-01 | SFTP sync must ask for the host, port, user, password and remote path. | D |
| SFTP-02 | For public key authentication, the user can pick a key from the key manager or paste a private key, with its passphrase. | D |

### Key manager

| ID | Requirement | Basis |
| --- | --- | --- |
| KEY-01 | The key manager must generate SSH key pairs of the types DSA, RSA, ECDSA and ED25519. | D |
| KEY-02 | The user can import existing SSH keys. | D |
| KEY-03 | A tap on a key must show its public key for copying. The private key must stay in the app. | D |
| KEY-04 | The key manager must also generate, import and delete PGP keys for note encryption. | D, C |

## Security

The app protects notes at three levels: encryption of single notes, encryption of a whole repository folder, and a lock on the app.

### Note encryption

| ID | Requirement | Basis |
| --- | --- | --- |
| ENC-01 | The user can pick one of four encryption methods for each repository. The method applies to the new notes of that repository. | D |
| ENC-02 | For the password method, the user can copy the device salt to another device. If the salt or the password is lost, nobody can decrypt the notes. | D |
| ENC-03 | The app must decrypt a note only at the moment the user opens it. | D |
| ENC-04 | By default, the search index must hold the content of encrypted notes. The user can keep that content out of the index. | D |
| ENC-05 | Encrypted notes must keep their own file extension at each save. | I |
| ENC-06 | Pandoc export and text appends from a share must work on encrypted notes. | C, I |

The four methods must work as follows:

| Method | Key | Behavior | Basis |
| --- | --- | --- | --- |
| End-to-end | A password that the app keeps in the Android Keystore | Each file holds its salt and the data for decryption. A recipient needs only the password. | D |
| Password | A password that the user types | The app stores only an Argon2id hash of the password, with a random salt. Another device needs the same password and the same device salt. | D |
| OpenPGP app | A key in an external OpenPGP app | The external app encrypts and decrypts through the OpenPGP interface. | D |
| In-app PGP | A PGP key from the key manager | The app encrypts and decrypts with no further input. | D |

### Encrypted repositories

| ID | Requirement | Basis |
| --- | --- | --- |
| GCF-01 | The user can create a new gocryptfs-encrypted repository, or open an existing gocryptfs folder, such as one from a computer. | D |
| GCF-02 | The app must encrypt each file and each file name on its own, so that file sync tools can carry the folder. | D |
| GCF-03 | Decrypted notes must never leave the device. | D |
| GCF-04 | The encrypted repository choice must appear only on devices whose processor is 64-bit ARM or x86_64. | D |
| GCF-05 | Before unlock, the app must show no notes of the repository. After a cancelled or failed unlock, the app must return to the repository list. | C |
| GCF-06 | Without the password, nobody can decrypt the notes of an encrypted repository. | D |

### Biometric unlock

| ID | Requirement | Basis |
| --- | --- | --- |
| BIO-01 | The user can unlock encrypted repositories and password-encrypted repositories with a fingerprint or face. | D |
| BIO-02 | The user can turn biometric unlock on at creation, after a password unlock, or in the repository configuration. The password must always work too. | D |
| BIO-03 | The app must never store the password. It must keep only a key derived from it, in the Android Keystore, and release that key only after biometric authentication. | D |
| BIO-04 | If the enrolled biometrics, the repository password or the salt change, the app must turn biometric unlock off. | D |

### App lock

| ID | Requirement | Basis |
| --- | --- | --- |
| LOCK-01 | The user can lock the app with a passcode. The app must ask for it at each start and after the lock timeout. | D |
| LOCK-02 | The user can unlock with biometrics in place of the passcode. | D |
| LOCK-03 | The lock timeout must be at most 30 minutes. | D |
| LOCK-04 | If a timeout is set, the notes screen must show a button that locks the app at once. | D |
| LOCK-05 | Launcher shortcuts, widgets and incoming shares must not bypass the lock. | C, I |
| LOCK-06 | App lock must stay separate from the unlock of encrypted repositories. | D |

## Backup and recovery

The app gives four ways back to lost text: the recycle bin, the revisions of a note, backups, and the history on the sync remote.

### Backups

| ID | Requirement | Basis |
| --- | --- | --- |
| BAK-01 | The user can turn on automatic backups and pick a target folder and an interval: 30 minutes, 1, 6 or 12 hours, daily or weekly. | D |
| BAK-02 | Backups must hold the notes in private storage, the encrypted repositories and the keys. They must not hold notes in external folders. | D, C |
| BAK-03 | The user can start a backup at once. The user can also make a backup inside private storage and share it. | D |
| BAK-04 | The user can choose the content of a backup, fonts included. | D |
| BAK-05 | The user can protect backups with a password. The app must then write an AES-256 encrypted ZIP archive, and a restore must ask for the password. | D, C |
| BAK-06 | The user can keep a maximum number of backups, or delete backups older than a set number of days. | D |
| BAK-07 | The app must ask the user to exempt it from battery optimization, so that backups run on time. | C |
| BAK-08 | The user can export and import each item in the list below on its own. | D |
| BAK-09 | A restore must list the backups in private storage. It must also accept a backup file from storage. | D |
| BAK-10 | The user can choose which parts of a backup to restore, such as databases, configuration and templates. | D |
| BAK-11 | Before a reset erases all app data, the app must ask the user to agree. Nobody can undo a reset. | D, I |

The items with their own export and import are:

- Fonts.
- Keyboard shortcuts.
- Markdown buttons and the toolbar layout.
- Memo entries.
- Saved searches.
- Templates, together with Markdown styles.
- Text snippets.

### Recycle bin

| ID | Requirement | Basis |
| --- | --- | --- |
| BIN-01 | Each repository must have its own recycle bin, which is on by default. | D |
| BIN-02 | By default, the bin must delete items after 7 days. The user can set 0 to 30 days, and 0 keeps items forever. | D |
| BIN-03 | A restore must put the file back in the folder that it came from. | D |

## Sharing and integration

The app sends notes to other apps and to the home screen. It takes in text, links and images that other apps share.

### Share a note

| ID | Requirement | Basis |
| --- | --- | --- |
| SHARE-01 | The user can share a note as its file, a PDF, an HTML page, an image, a template, or rendered HTML on the clipboard. | D |
| SHARE-02 | The user can also turn a note into a deep link, a pinned notification or a launcher shortcut. | D |
| SHARE-03 | PDF and HTML output must use a print stylesheet that the user can edit. | D |
| SHARE-04 | PDF export must write the file without the system print dialog, and must render formulas. | C, D |
| SHARE-05 | A pinned notification must show the note. Its expanded form must have a close button. | D |

### Export through Pandoc

| ID | Requirement | Basis |
| --- | --- | --- |
| PAN-01 | The user can export a note to DOCX, EPUB, ODT or HTML through Pandoc in the Termux app. | D |
| PAN-02 | The app must ask for the Android permission to run commands in Termux. | D |
| PAN-03 | The user must give the absolute path of the repository folder once. The app then sends the note to Pandoc in Termux. | D |
| PAN-04 | Relative image links and encrypted notes must work in the export. | C |

The export needs this setup in Termux, which the user does outside the app:

- Storage access for Termux, with `termux-setup-storage`.
- The line `allow-external-apps=true` in `~/.termux/termux.properties`.
- Pandoc, with `pkg install pandoc`.

### Launcher shortcuts and widgets

| ID | Requirement | Basis |
| --- | --- | --- |
| SHORT-01 | The app must offer the launcher shortcuts in the first table below. The user can set the label of each shortcut. | D |
| SHORT-02 | A tile in the Android notification shade must create a new drawing note. | D |
| WID-01 | The app must offer the home-screen widgets in the second table below. | D |
| WID-02 | Widgets must follow the title or file name choice of the notes list. | I |
| WID-03 | After unlock, a widget must open an encrypted note. | I |

| Shortcut | Action | Basis |
| --- | --- | --- |
| Note | Opens a chosen note | D |
| Quick note | Opens a quick note | D |
| New note of a type | Creates a drawing, audio, task or text note | D |
| Fleeting note | Opens edit mode on a new note in a chosen repository | D |
| Fleeting note with template | Opens edit mode on a new note, filled from a chosen template | D |
| Folder | Opens a chosen folder of a chosen repository | D |
| Search | Opens the app with the search field active | D |
| Daily note | Opens the note for today, or creates it. A note for today that sync brought from another device counts. | D |
| Most opened | Opens one of the notes that the user opens most | D |
| One-way sync | Runs a download-only or an upload-only sync | D |
| Media file | Opens a media file from the gallery | D |
| Citation file | Opens a citation file | C |

| Widget | Shows | Basis |
| --- | --- | --- |
| Note | The content of one note. The user can hide its title and set its text size. | D |
| Task note | The tasks of a task note | D |
| Recent notes | The notes that the user used last | D |
| Folder notes | The notes of a chosen folder | D |
| Tags | All tags of the repository | D |
| Memo | The memo, for quick entries | D |

### Deep links

| ID | Requirement | Basis |
| --- | --- | --- |
| DL-01 | The user can share a note as a deep link, by path or by note ID. | D |
| DL-02 | The app must accept a custom-scheme form and an HTTPS app-link form, as in the block below. The user can choose the form for sharing. | D |
| DL-03 | Deep links must write each space as `%20`. | C |
| DL-04 | A deep link must open its note in the app. | D |

```
<scheme>://<repository>/<path>
<scheme>://<repository>/?id=<note ID>
https://<host>/<prefix>/<repository>/<path>
https://<host>/<prefix>/<repository>/?id=<note ID>
```

The section on external interfaces gives the reference values of the scheme, host and prefix.

### Content from other apps

| ID | Requirement | Basis |
| --- | --- | --- |
| IN-01 | A web page that a browser shares must offer the five actions in the list below. | D |
| IN-02 | The user can set the format of bookmark notes, video notes and web clips. The video format must accept `$description$` for the video description. | D |
| IN-03 | A web clip must store the page URL in the `source` key. | C |
| IN-04 | For pages behind a login, the app must offer a built-in converter from HTML to Markdown. | D |
| IN-05 | Shared text can become a new note, go to the end of a chosen note, or go to the memo. | D |
| IN-06 | Several shared images can go into one note. | D |
| IN-07 | For a new note from a share, the user can pick the folder. The app must remember the last folder. | D |
| IN-08 | An open note must show text that a share or a shortcut appended, with no reopen. | C |

The five actions for a shared web page are:

1. New note: the page content, converted to Markdown.
2. Add to note: the page URL, added to a chosen note.
3. New bookmark note for the page.
4. Video note: a note for a YouTube video.
5. Add page content: the page, downloaded, converted to Markdown and added to the end of a chosen note.

### Tasker

| ID | Requirement | Basis |
| --- | --- | --- |
| TSK-01 | The app must offer four Tasker plugin actions: create a note, get the content of a note, list notes, and add content to an existing note. | D, C |
| TSK-02 | The create action must accept Tasker variables for the content and the file name. It must write to a location that the user set in the action. | D |
| TSK-03 | An exported service intent must rescan the notes of a repository that an extra names. | D |

## Customization

The user can change the colors and fonts of the app and of rendered Markdown, the keyboard shortcuts and the language.

### App theme

| ID | Requirement | Basis |
| --- | --- | --- |
| THEME-01 | The app must have a light and a dark base theme. The user can let the app follow the system choice. | D |
| THEME-02 | For each base theme, the user can set the accent color, background color, toolbar color, viewer font, editor font and Markdown style. | D |
| THEME-03 | The app must offer a palette of similar range to the reference: 12 accent colors and about 19 light and dark background presets. | D |
| THEME-04 | On Android 12 and later, the user can use the wallpaper colors of the system in place of the accent, toolbar and background colors. | D |
| THEME-05 | The user can choose among alternate launcher icons, 15 in the reference. On Android 13 and later, the app must offer a monochrome themed icon. | D, C |
| THEME-06 | The user can choose the interface font from at least three fonts. | C |
| THEME-07 | The user can set the scrollbar size. | C |

### Markdown style

| ID | Requirement | Basis |
| --- | --- | --- |
| STYLE-01 | The user can pick separate Markdown styles for the light and the dark theme. | D |
| STYLE-02 | A style must hold colors for text, headings, bold, italic, links, code, code background, highlight, highlighted text, blockquotes, list bullets and rules. | D |
| STYLE-03 | A style must also hold the bullet width, heading break height, rule height and heading size. It must also switch link brackets and link underlines on or off. | D, C |
| STYLE-04 | A style must also hold fonts for code, headings, blockquotes, the editor and the viewer. Style fonts must override theme fonts. | D, C |
| STYLE-05 | The app must ship built-in styles as starting points, at least five in the reference. A tap on a style must preview it. | D, C |
| STYLE-06 | The user can export and import styles as JSON files in the format of the section on external interfaces. | D |
| STYLE-07 | The color picker must accept a typed hex value. | C |

### Fonts

| ID | Requirement | Basis |
| --- | --- | --- |
| FONT-01 | The user can set separate viewer and editor fonts for each base theme. | D |
| FONT-02 | The app must bundle at least five fonts, among them a monospace font and a font for readers with dyslexia. | D |
| FONT-03 | The user can import a TTF file from storage. | D |
| FONT-04 | The user can download any Google Font, with search, a filter by category and a choice of weight. The categories are display, handwriting, monospace, sans-serif and serif. | D |
| FONT-05 | A long-press on a font must offer to delete it. The app must delete it only after the user agrees. | D, C |

### Keyboard

| ID | Requirement | Basis |
| --- | --- | --- |
| KBD-01 | Each built-in action, headings and text snippets included, must have a hardware keyboard shortcut. The user can remap each shortcut. | D |
| KBD-02 | The user can reset the shortcuts to their defaults. | C |
| KBD-03 | A toolbar with Ctrl, the arrow keys and other meta keys must make shortcuts usable on touch screens. | D |
| KBD-04 | Backups must include the custom shortcuts. | D |

### Languages

| ID | Requirement | Basis |
| --- | --- | --- |
| L10N-01 | The interface must be available in the languages that follow this table. | D, C |

The languages are Arabic, Bulgarian, Catalan, Simplified Chinese, Traditional Chinese, Dutch, English, French, German and Hindi. They also include Italian, Persian, Portuguese, Brazilian Portuguese, Romanian, Russian, Spanish, Tagalog, Turkish, Ukrainian and Vietnamese.

## Plugins

A plugin is a separate Android app that adds actions to the main app, mostly through an editor toolbar button. A plugin uses an online service only for a function that needs one.

| ID | Requirement | Basis |
| --- | --- | --- |
| PLUG-01 | The app must detect installed plugins. It must show them in the left drawer and as toolbar buttons. | D |
| PLUG-02 | The user can enable or disable each plugin. | D |
| PLUG-03 | The user can allow plugins that the developer did not sign. | D |
| PLUG-04 | The plugin interface must carry a version. After a major app update, older plugins can stop until they update. | D |
| PLUG-05 | The plugin interface must be public, so that other developers can build plugins. | D |

The plugins of the reference app behave as follows:

| Plugin | Behavior | Basis |
| --- | --- | --- |
| AI actions | Runs summarize, rewrite and expand on the selected text with a language model on the device, with no network. The user can add, edit and delete custom actions. | D |
| AI chat | Opens a chat with a server that offers an OpenAI-compatible API, with the API key of the user. The user can copy points from the chat into the note. | D |
| Alarm | Sets reminders on text and tasks, as the rules below the table state. | D |
| Anki | Sends cards to AnkiDroid through its API, in one of the three formats below the table. | D |
| Barcode | Turns the selected text into a barcode, and scans a barcode into text. It shows a preview before the insert. | D |
| Document scanner | Scans pages with the camera and inserts them into the note as a PDF attachment. The user can adjust each page. | D |
| LaTeX symbols | Searches mathematical symbols by name and inserts their LaTeX code. | D |
| Location | Inserts the current location in a format that the user defines. | D |
| Mermaid | Renders Mermaid diagram text, such as flowcharts, sequence diagrams, mind maps and timelines. | D |
| OCR | Reads text from a photo or an image into the note, in more than 100 languages. | D |
| Speech to text | Writes dictated speech into the note through the speech recognizer of the system. | D |
| Speed read | Flashes the text word by word, at a words-per-minute rate that the user sets. It accepts text that other apps share. | D |
| Telegraph | Publishes the note as a public Telegraph page and returns its link. | D |
| Text utilities | Removes line breaks, splits text into lines, changes letter case (upper, lower, title, swap), adds or removes task markers, and inserts month and year tables. | D |
| Todo.txt | Toggles todo.txt tasks and sets their priority, due date and completion date. A completion date also marks the task done. Only a line that starts with a priority, such as `(A)`, counts as a task. | D |
| Translate | Translates the selected text with a model on the device. | D |

### Alarm rules

A reminder is a line of the form `[scheduled]: <YYYY-MM-DD HH:MM>`, with the reminder text on the next line.

| ID | Requirement | Basis |
| --- | --- | --- |
| ALM-01 | At the set time, the plugin must show a notification with the reminder text. A tap on it must open the note. | D |
| ALM-02 | If the user completes or deletes the reminder, the plugin must comment out the reminder line. | D |
| ALM-03 | The toolbar button must open a date and time picker. A swipe on a task in a task note must also set a reminder. | D |

### Anki card formats

The Anki plugin must accept these three card formats:

```
# Question
Answer
```

```
Question
---
Answer
```

```
Q: Question
A: Answer
```

## External interfaces and file formats

A compatible app must read and write these formats without loss, because users keep the same files open in other tools.

### Files and syntax

| Interface | Contract | Basis |
| --- | --- | --- |
| Note files | The extensions of REPO-07, with LF or CRLF line endings | D, C |
| Markdown | CommonMark 0.30 with the extensions of the Markdown dialect table | D |
| Frontmatter | YAML between two `---` lines, with the keys of the frontmatter table | D |
| Org files | An `:ID:` line in a `:PROPERTIES:` drawer, and Org-roam links of the form `[[id:<ID>][Title]]` | D |
| File names | No control characters and none of the ten characters of NOTE-08. Any script and emoji are valid. | D |
| Conflict copies | `<name> (conflict yyyy-MM-dd HHmmss).<extension>` in the folder of the note | D, I |
| Date patterns | The letters of the Java `SimpleDateFormat` class, such as `yyyy`, `MM`, `dd`, `HH`, `mm`, `ss` and `EE`. Text in single quotes is literal. | D |
| Variables | `$name$` and `$$<pattern>$$` at creation. `${key}$` and `${$<pattern>$}$` in view mode. | D |
| Repository configuration | Lines of the form `key = value` with the keys of REPO-13, in a configuration folder that sync carries | D, C |
| Exclusion patterns | The rules under the repository properties | D, C |
| Markdown style | A JSON object with the keys in the table below | D |
| Backup archive | A ZIP archive. With a password, AES-256 encryption. | C |
| Citations | BibTeX `.bib` and CSL JSON `.json` files. Styles from the public CSL style repository. | D |
| Tasks for the plugin | The todo.txt format | D |

A Markdown style file holds these keys. The keys come from a sample file in the user guide, and the analyst inferred part of their meaning.

| Key | Type | Meaning | Basis |
| --- | --- | --- | --- |
| `Name` | String | Name of the style | D, I |
| `Style` | String | `Light` or `Dark` | D, I |
| `TextColor` | Color | Body text | D, I |
| `Heading` | Color | Headings | D, I |
| `Emphasis` | Color | Italic text | D, I |
| `StrongEmphasis` | Color | Bold text | D, I |
| `Link` | Color | Links | D, I |
| `Code` | Color | Code text | D, I |
| `CodeBackground` | Color | Code background | D, I |
| `Highlight` | Color | Highlight background | D, I |
| `HighlightForeground` | Color | Highlighted text | D, I |
| `BlockQuote` | Color | Blockquote mark | D, I |
| `ListBullet` | Color | List bullets | D, I |
| `ThematicBreak` | Color | Horizontal rules | D, I |
| `Spoiler` | Color | Spoiler cover | I |
| `UnderlinedLinks` | Boolean | Underline under links | D, I |
| `ShowLinkBrackets` | Boolean | Brackets around link text | D, I |
| `BlockQuoteWidth` | Integer | Width of the blockquote mark | I |
| `BulletWidth` | Integer | Width of list bullets | D, I |
| `HeadingBreakHeight` | Integer | Height of the line under headings | D, I |
| `ThematicBreakHeight` | Integer | Height of horizontal rules | D, I |

Colors are strings of the form `#RRGGBB`. The sources do not give the keys for fonts, heading size and the dark code theme.

### Platform interfaces

| Interface | Contract | Basis |
| --- | --- | --- |
| Incoming shares | Text, URLs, and one or more images | D |
| Open with | Markdown, text, XML, JSON and YAML files from file managers | C |
| Document provider | The private repositories, in the system Files app | D |
| Home screen | Launcher shortcuts, six widgets and one notification-shade tile | D |
| Tasker | Four plugin actions and an exported service intent that rescans a repository | D, C |
| Termux | The permission to run commands, external app access in Termux, and Pandoc | D |
| OpenPGP | The OpenPGP interface of an external key app | D |
| AnkiDroid | The AnkiDroid API, through the Anki plugin | D |
| Text actions | Text actions of other apps, in the custom selection toolbar | D |

### Network interfaces

| Service | Use | Basis |
| --- | --- | --- |
| Git server | HTTPS with a user name and a password or token, or SSH with keys | D |
| Dropbox | The Dropbox API after a sign-in, with access to the whole account | D, C |
| WebDAV | HTTPS with a user name and a password, with an optional trust of a self-signed certificate | D |
| SFTP | SSH with a password or a key | D |
| Web pages | Downloads of shared pages and online images | D |
| Google Fonts | The font catalog and font downloads | D |
| CSL styles | Style downloads | D |
| Map images | Images for `latlong:` links, from a service that the sources do not name | D, I |
| Telegraph | Page publishing, through the plugin | D |
| OpenAI-compatible API | Chat, through the plugin, with the key of the user | D |

### Identity-bound values

These values belong to the reference app. The new app must use its own values. Only the product owner can accept a reference value for compatibility.

| Value in the reference app | Purpose |
| --- | --- |
| `org.eu.thedoc.zettelnotes` | Android package name |
| `znotes://` | Deep link scheme |
| `https://thedoc.eu.org/app-links/zettel-notes/` | Host and prefix of HTTPS deep links |
| `org.eu.thedoc.zettelnotes.action.SCAN_NOTES` | Intent action that rescans a repository |
| `EXTRAS_REPOSITORY` | Intent extra with the repository name |
| `.zettel-notes` | Name of the app configuration folder, which sync carries |

## Non-functional requirements

These requirements apply across all functions of the app.

| ID | Requirement | Basis |
| --- | --- | --- |
| NFR-01 | Note data must leave the device only through actions that the user sets up, such as sync, sharing, downloads and plugins. | D, I |
| NFR-02 | The app must reach only its private storage, the folders that the user grants, and the files that the user picks. | D |
| NFR-03 | The app must ask for each Android permission at the first use of the function that needs it, such as notifications, camera, microphone or biometrics. | C, I |
| NFR-04 | Search must return results with no wait that the user notices. The sources give no number. | D |
| NFR-05 | The notes list must read only the start of each note for its preview, so that large repositories scroll without delay. | D |
| NFR-06 | The app must open and edit large text files. | C |
| NFR-07 | Bulk delete and bulk move must work on more than 999 files at once. | C |
| NFR-08 | The scan and the index of notes must work offline. | C |
| NFR-09 | The app must never overwrite a change from outside without a copy. Conflict copies, the deletion guard, the recycle bin, revisions and backups serve this rule. | D |
| NFR-10 | Sync and text-to-speech must use separate notification channels. | C |
| NFR-11 | The app must work on phones and tablets, in split screen, in desktop mode and with hardware keyboards. | D |
| NFR-12 | Each function that needs Android 12 or 13, or a 64-bit processor, must hide on devices without it. | D, I |

## Open questions

The sources leave the behaviors below open. A black-box test of the reference app on a device can answer most of them. The last two questions need a decision of the product owner.

| ID | Question | Related |
| --- | --- | --- |
| Q-01 | Which character replaces a forbidden character in a file name? | NOTE-08 |
| Q-02 | How does the app combine the date format and the title in the name of a new note? | NOTE-07 |
| Q-03 | If both the file name and the `date` key hold a date, which one does the notes list show? | NOTE-13 |
| Q-04 | How does the app read a `date` value with 6 to 13 digits? | NOTE-14 |
| Q-05 | If two notes in different folders share a file name, which note does a wiki link open? | LINK-01 |
| Q-06 | What happens after a tap on a link to a note that does not exist? | LINK-11 |
| Q-07 | After the extract action, does a link to the new note replace the selected text? | LINK-15 |
| Q-08 | Does a rename of a note or a media file update the links to it? | NOTE-17, GAL-02 |
| Q-09 | What does focus mode change on the screen? | EDIT-14 |
| Q-10 | What do the toolbar actions for text configuration, icons and sync tags do? | Editor toolbar |
| Q-11 | Which markup does the underline action insert? | EDIT-11 |
| Q-12 | Which languages does syntax coloring support? | VIEW-04 |
| Q-13 | Which service supplies the map images for `latlong:` links? | Markdown dialect |
| Q-14 | How do pin, bookmark and star differ, and where do bookmarked notes appear? | NAV-16 |
| Q-15 | Which filter chips do search and saved searches offer? | SRCH-07 |
| Q-16 | Does the tags tab of the right drawer show the tags of the open note or of the repository? | NAV-31 |
| Q-17 | Does a search for several words need the words in the typed order? An example in the user guide suggests an order. | SRCH-03 |
| Q-18 | Which choices does the add-note button offer? | NAV-17 |
| Q-19 | What is the quick note that a launcher shortcut opens? | Launcher shortcuts |
| Q-20 | How does the app name a daily note and find the note for today? | Launcher shortcuts |
| Q-21 | Does the app keep the memo, templates, snippets and revisions in the repository or in app data, and does sync carry them? | MEMO-01, REV-01 |
| Q-22 | How long does the app keep revisions? | REV-01 |
| Q-23 | What is the file format and extension of an encrypted note? Does a new method also encrypt existing notes? | ENC-01, ENC-05 |
| Q-24 | Where is the configuration folder, and what is its file layout? How does WebDAV sync carry it, given that WebDAV skips names with a leading dot? | REPO-13, DAV-03 |
| Q-25 | Does the deletion guard of SYNC-17 apply to Dropbox, WebDAV and SFTP, and with which threshold? Where is the sync-trash folder? | SYNC-17 |
| Q-26 | What does the reset of a Git repository do? | GIT-10 |
| Q-27 | How do backups include encrypted repositories and keys, given that backups exclude external folders? | BAK-02 |
| Q-28 | What is the default pause for auto-save? | EDIT-03 |
| Q-29 | Which variables, other than `$description$`, do the formats for bookmark, video and web clip notes accept? | IN-02 |
| Q-30 | How does a reminder line look after the user completes or deletes the reminder? | ALM-02 |
| Q-31 | Does the app send crash reports, and can the user turn them off? The release notes name a crash-reporting library. | GEN-04 |
| Q-32 | Which trigger aliases exist by default? The release notes also name `@@`, `++` and `+?`. | EDIT-15 |
| Q-33 | What does the TOC symbol `round` do? An example uses it, but the symbol list leaves it out. | TOC-03 |
| Q-34 | How does `${key}$` show a list value? | FM-06 |
| Q-35 | Which Org markup does view mode render? | NOTE-01 |
| Q-36 | Must note files be UTF-8, or does the app read other encodings? | NOTE-01 |
| Q-37 | Can the storage manager delete files, or only list and share them? | REPO-11 |
| Q-38 | How does the app name an attachment whose name already exists? | ATT-01 |
| Q-39 | Do the open counts, recent notes and navigation history stay on one device, or does sync carry them? | NOTE-12 |
| Q-40 | Can the user reverse the sort order of the notes list? | NAV-11 |
| Q-41 | Which accessibility functions exist beyond fonts and text sizes? | NFR |
| Q-42 | Product owner: must the new app read the identity-bound values of the reference app, such as its deep links and configuration folder, so that users can migrate? | Identity-bound values |
| Q-43 | Product owner: must the new app accept plugins that the reference plugin interface supports? | PLUG-05 |

### Source conflicts

The two sources disagree on the points below. The spec follows the last column.

| Topic | User guide | Release notes | Spec follows |
| --- | --- | --- | --- |
| Key for excluded paths | `excluded_paths` | `excluded_files` | The user guide |
| Superscript and subscript | `^text^` raises and `~text~` lowers | The reverse | The user guide |
| Deletion guard | Git only | All sync methods | Both, with Q-25 |
| Configuration folder | WebDAV skips folders with a leading dot | The folder syncs | Both, with Q-24 |
| Backup scope | Notes in private storage only | Also encrypted repositories and keys | Both, with Q-27 |
| Languages | 19 languages | Also Bulgarian and Brazilian Portuguese | Both |
| Author trigger | `@?` | `@@` | The user guide, with Q-32 |

The plugin overview of the user guide lists 16 plugins, and a separate page adds a Mermaid plugin. The spec includes the Mermaid plugin and leaves out the donation plugin.

