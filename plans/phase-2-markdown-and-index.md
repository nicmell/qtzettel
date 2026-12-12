# Phase 2: Markdown and index

## Goal

After this phase, the core can parse a note into a block model and read its metadata. It keeps an
index of each repository, resolves links and answers searches. The phase has no interface. These
are steps 7 to 11 of the version 1 plan.

## Before you start

- Phase 1 is merged. This phase reads files through `NoteStore` and uses `RepositoryConfig`.
- The intermediate phase is merged too, in pull request #11. The configuration is
  `.qtzettel/config.json`. `comparisonKey()` of `src/core/textkey.h` gives the form of a text for
  comparisons. Notes can be UTF-16 or UTF-32. Read the descriptions of pull requests #10 and #11.
- Decisions that apply: D3, D4, D5, D6, D7, D8 and D9.
- md4c is the target `md4c` from phase 0. Qt Sql is linked to `qtzettel_core`.
- The SQLite plugin of Qt 6.12 for macOS has FTS5 and the porter stemmer. This was measured on
  the file `plugins/sqldrivers/libqsqlite.dylib`.
- A test program gets Qt Sql through `qtzettel_core`, and does not link `Qt6::Sql` itself. With a
  direct link, `androiddeployqt` puts only the plugin `qsqlite` into the APK of a test. It then
  refuses the APK, because the platform plugin of Android is missing. Without the direct link, the
  APK holds both plugins. This was measured with `unzip -l` on the APKs of `tst_noteindex`,
  `tst_linkresolver` and `tst_searchquery`. The app links Qt Gui, which brings the platform
  plugin, and links Qt Sql directly for `qsqlite` (pull request #9).

## Requirements

### Markdown

| ID | Requirement |
|---|---|
| VIEW-01 | View mode must render CommonMark 0.30 with the extensions in the dialect table below. |

| Element | Source syntax | Result in view mode | Version 1 |
|---|---|---|---|
| Bold | `**text**` or `__text__` | Bold text | Yes |
| Italic | `*text*` or `_text_` | Italic text | Yes |
| Strikethrough | `~~text~~` | Struck text | Yes |
| Superscript | `^text^` | Raised text | Yes |
| Subscript | `~text~` | Lowered text | Yes |
| Highlight | `==text==` | Marked text | Yes |
| Spoiler | `\|\|text\|\|` | Hidden text. A tap shows it and a long-press copies it | Yes |
| Heading | 1 to 6 `#` signs at the start of a line | Heading of that level | Yes |
| Inline code | Text in single backticks | Code text | Yes |
| Code block | Text between two lines of three backticks, with an optional language name | Code block | Yes, with no colors (D7) |
| Link | `[text](target)` or `<target>` | Link | Yes |
| List | `- item` or `1. item` | Bullet or numbered list | Yes |
| Blockquote | `>` at the start of a line | Quote | Yes |
| Task | `- [ ] text`, or `x` or `X` in the brackets for a done task | Checkbox item. The brackets must come first after the list marker | Yes |
| Rule | `---`, `***` or `___` alone on a line | Horizontal rule | Yes |
| Comment | `<!-- text -->` | Nothing | Yes |
| Table | Pipe table | Table | Yes |
| Image | `![alt](path)` | Image. A PDF target shows a preview | Yes |
| Footnote | `text[^id]` and a line `[^id]: note` | Numbered footnote | Yes |
| Math | `$formula$` inline, or `$$` lines around a block | Rendered formula | The source in a box (D6) |
| Contents | `[TOC]` alone in a paragraph | Table of contents | Yes |
| Color | A hex value such as `#3A7BD5` | Color sample | Yes |
| Emoji | `:alias:` | Emoji | Plain text (D9) |
| Tag and author | `#tag` and `@name` | Links that start a search | Yes |
| Note link | `[[target]]` | Link to a note | Yes |
| Variable | `${key}$` | Value of a frontmatter key | Yes |

View mode must also render these inline HTML tags. An `img` tag can set the image width.

```
a b br code del em i img ins kbd mark s strike strong sub sup u
```

Each other HTML tag keeps only its text.

### Frontmatter, tags and links

| ID | Requirement |
|---|---|
| FM-01 | Frontmatter must be the first block of the file, between two lines of `---`. |
| FM-02 | The app must read frontmatter with LF or CRLF line endings. |
| FM-03 | The app must open a note with empty or broken frontmatter. Edit mode must mark the error. |
| TAG-01 | A `#` followed by a tag must mark a tag in the text. A tag can contain letters, digits, `_`, `-` and `/`. |
| TAG-02 | In the text, a tag with spaces must stand between two `#` signs, such as `#reading list#`. |
| TAG-03 | The frontmatter keys `tags`, `tag` and `keywords` must hold tags. Their values can contain spaces and commas. |
| TAG-04 | A `/` in a tag must make a hierarchy, such as `#travel/italy`. |
| TAG-05 | Tags must match in any letter case. The app must show each tag in the letter case of its first occurrence. |
| TAG-06 | A backslash before `#` or `@` must stop the text from becoming a tag or an author. |
| TAG-07 | The app must not read tags, authors or emoji aliases inside code. |
| TAG-08 | An `@` followed by a name must mark an author in the text. The frontmatter keys `author` and `authors` must hold authors. |
| LINK-01 | A wiki link `[[target]]` must open the target note. The target can include or leave out the file extension. A label can follow a vertical bar. |
| LINK-02 | A target that starts with `/` must resolve from the repository root. Other targets, such as `../file.md`, must resolve from the folder of the note. |
| LINK-03 | A target equal to a note ID must open that note. |
| LINK-05 | A target that ends with `/` must open that folder in the notes list. |
| LINK-06 | `[[note#Heading]]` must open the note and scroll to the heading in view mode. `[[#Heading]]` must scroll to a heading in the current note. |
| LINK-07 | A heading reference must match the heading text or its slug. A slug is the heading in lowercase, with a hyphen for each space or other non-alphanumeric character. |
| LINK-08 | `[text](#slug)` must scroll to the heading with that slug in the current note. |
| LINK-09 | In `[text](path)` links, the app must write each space as `%20`. It must also resolve targets with percent-encoded or HTML-escaped characters. |
| LINK-10 | Links with a URI scheme, such as `https:` or `obsidian:`, must open outside the app. They must not count as note links. |
| LINK-11 | A note link to a missing or excluded file must show as invalid. |
| LINK-14 | The backlinks of a note must list each note with a link that resolves to it, and no other note. |

The app must read these frontmatter keys:

| Key | Meaning |
|---|---|
| `title` | Title of the note, for the title sources that use it |
| `tags`, `tag`, `keywords` | Tags |
| `author`, `authors` | Authors |
| `source`, `url` | One source URL or a list of them |
| `bookmark`, `pin`, `star` | Marks the note as important. `bookmark: true` bookmarks it |
| `id`, `uid` | Note ID. The value must match the ID pattern of the repository |
| `date` | Creation date, at least 6 digits of `yyyyMMddHHmmss` |
| `note_type` | Note type. Version 1 reads it and does nothing with it |

### Metadata and index

| ID | Requirement |
|---|---|
| GEN-09 | The note files are the source of truth. The app must be able to rebuild its search index and caches from the files. |
| REPO-08 | The default title source must use the frontmatter title, else the first heading, else the file name. |
| REPO-09 | A first heading can be a `#` heading or a line underlined with `===`. The first-line source must use the first line in any form. |
| REPO-18 | The tags of excluded files must not appear in the attributes, and their backlinks must not appear in the lists. Links to excluded files must show as invalid. |
| NOTE-12 | The app must count how often the user opens each note. Sorting uses this count. |
| NOTE-13 | The notes list must show a creation date from the file name or from the frontmatter key `date`. Without either, it must show the last modified time of the file. |
| NOTE-14 | A `date` value must have at least 6 digits in the pattern `yyyyMMddHHmmss`. The app must ignore values in other formats, such as `2026-03-05 09:15`. |
| NOTE-16 | The note information dialog must show the word count, character count, reading time and backlinks of the note. |
| NAV-08 | The preview must use only the first 50 words of a note. A cut preview must end with an ellipsis. |
| NAV-11 | The user can sort notes by title, last edit time, creation time, word count, file name or open count. |
| NAV-16 | Pinned notes must stay at the top of the list. |
| NAV-24 | The attributes section must list tags, authors and each frontmatter property that the user adds to it. |
| NAV-28 | The outline must leave out heading-like lines inside code blocks. |
| NFR-05 | The notes list must read only the start of each note for its preview, so that large repositories scroll without delay. |
| NFR-08 | The scan and the index of notes must work offline. |

### Search

| ID | Requirement |
|---|---|
| SRCH-01 | The app must keep a full-text index of the note contents of each repository. |
| SRCH-03 | Search must match words, not exact text. It must also find close variants of a word. |
| SRCH-04 | Query terms can contain `#`, `@`, `_`, `-` and `/`, so that the user can search for tags, authors and paths. |
| SRCH-06 | The user can limit search to the current folder. |
| SRCH-07 | The user can sort results by date, title, word count, last modified time, open count or file name. |
| SRCH-08 | The index must update after each save and each sync, and after an external request for a rescan. |

| Query | Finds notes that contain |
|---|---|
| `alpha beta` | Both words |
| `alpha OR beta` | Either word |
| `alpha -beta` | `alpha` but not `beta`. An excluded term needs a normal term before it |
| `alph*` | A word that starts with `alph` |
| `#tag` | The tag |

## Design

| Type | Role |
|---|---|
| `Frontmatter` | Parses the frontmatter block. Changes the line of one key |
| `MarkdownParser` | Turns the body of a note into a `MarkdownDocument` |
| `MarkdownDocument` | The block model: a list of blocks, each with inline nodes and source lines |
| `NoteMetadata` | Title, ID, dates, tags, authors, links, headings, counts and preview of one note |
| `NoteIndex` | The SQLite index of one repository |
| `LocalState` | The second database: the open counts and the last opens of the notes |
| `LinkResolver` | Turns a link target into a note, a folder, an outside link or an invalid link |
| `SearchQuery` | Turns the text that the user typed into a query on the index |

### `Frontmatter`

- The block starts at line 1 with `---` and ends at the next line that is `---`. Remove it from
  the text before md4c sees the text. Keep the line count, so that body lines keep their numbers.
- Read a flat map: `key: scalar`, `key: [a, b]`, and `key:` with `- item` lines below it. Accept
  quoted scalars and the values `true` and `false`.
- Keep a value with a deeper structure as raw text. It is not an error.
- A block with no closing line, or a top-level line with no colon, is broken. The parser returns
  the line of the error, and the rest of the file is the body.
- One function changes one key: it replaces the line of the key, or adds one line, or adds a new
  block to a file that has none. All other lines stay the same.
- That function works on the text. The caller saves the text through `NoteStore::save()`, which
  keeps the encoding and the line ending of the file.
- A scalar of `tags`, `tag` or `keywords` splits at commas. A list item is one tag as written.

### `MarkdownParser`

Call `md_parse()` with these flags: `MD_FLAG_TABLES`, `MD_FLAG_STRIKETHROUGH`,
`MD_FLAG_TASKLISTS`, `MD_FLAG_WIKILINKS`, `MD_FLAG_SUPERSCRIPTS`, `MD_FLAG_SUBSCRIPTS`,
`MD_FLAG_FOOTNOTES`, `MD_FLAG_HIGHLIGHT` and `MD_FLAG_SPOILERS`. Add `MD_FLAG_LATEXMATHSPANS`,
except for a caller that turned inline math off.

Do not set `MD_FLAG_UNDERLINE`: it removes `_` as emphasis.

Block types:

- Text blocks: heading, paragraph, quote, code block, math block.
- Lists: list, list item.
- Other blocks: table, rule, HTML block, footnote definition, contents marker.

A list item has a task state: none, open or done.

Inline node types:

- Text and marks: text, strong, emphasis, underline, strike, superscript, subscript, mark,
  spoiler, code.
- Links: link, wiki link, image, footnote reference.
- Breaks: soft break, hard break.
- Nodes of our pass: tag, author, variable, color sample.
- Other nodes: math.

Each block has the first and the last line of its source. Later phases need the lines to toggle a
task in the file, to scroll to a heading and to mark errors.

md4c gives no position for a block. It gives each text piece as a pointer into the input. Take
the position of a block from its first text piece, and go back to the start of that line. For a
task item, `MD_BLOCK_LI_DETAIL` has `task_mark_offset`. A block with no text, such as a rule, has
no piece. `MD_FLAG_PRESERVEBLANKLINES` reports each run of blank lines with its count, and that can
give the line of such a block.

After md4c, one pass of our own reads the plain text pieces. It never reads code text.

| Syntax | Rule of the pass |
|---|---|
| `#tag` | `#` at the start of the text or after a space or an opening bracket, then letters, digits, `_`, `-` or `/` |
| `#two words#` | From `#` to the next `#` on the same line. No space after the first `#` or before the last one. No tag character after the last `#` |
| `#3A7BD5` | `#` and exactly 6 hex digits is a color sample, not a tag |
| `@name` | `@` at the start of the text or after a space or an opening bracket, then letters, digits, `_` or `-` |
| `\#` and `\@` | md4c gives the escaped `#` or `@` as a text piece of its own. The pass reads each piece apart, so that `#` or `@` starts no tag and no author |
| `${key}$` and `${$pattern$}$` | A variable node. View mode gives it a value in phase 4 |
| `[TOC]` | A paragraph that holds only this text becomes a contents marker |

Entities: md4c gives an entity, such as `&amp;`, as a text piece of the type `MD_TEXT_ENTITY`.
Decode numeric entities and the named entities `amp`, `lt`, `gt`, `quot`, `apos` and `nbsp`. Keep
each other entity as written.

HTML: md4c gives raw HTML, in a span and in an HTML block. Read the tags with a small tokenizer:

- `b` and `strong` give strong. `i` and `em` give emphasis. `u` and `ins` give underline.
- `s`, `del` and `strike` give strike. `sub`, `sup` and `mark` give their marks. `code` and `kbd`
  give code.
- `a` gives a link with its `href`. `img` gives an image with its `src` and its `width`. `br`
  gives a hard break.
- Drop each other tag and keep its text. Drop an HTML comment and its text.
- An HTML block becomes a paragraph with the nodes of its tags.
- Decode the entities of the text between the tags, as above.

### `NoteMetadata`

| Field | Rule |
|---|---|
| Title | By the title source of the repository. Default: frontmatter `title`, else the first heading, else the file name with no extension. "First line" is the first line of the body that is not empty, with no heading marker |
| Note ID | Frontmatter `id` or `uid`, else the match of `uid_regex` in the file name |
| Creation date | Frontmatter `date` with 6 or more digits (Q-03, Q-04). Else a run of 6 or more digits at the start of the file name. Else the modification time. Read an even count of digits with `QDateTime::fromString()` and the prefix of `yyyyMMddHHmmss` of that length |
| Tags | From the text and from the three keys. Drop each tag that `RepositoryConfig::isExcludedTag()` names. Keep the display form and the key from `comparisonKey()` |
| Authors | From the text and from `author` and `authors`. Keep the display form and the key |
| Attributes | Each top-level key of the frontmatter with a scalar or a list value |
| Flags | Pinned for `pin: true`. Bookmarked for `bookmark: true` or `star: true` (Q-14) |
| Links | Each wiki link and each Markdown link with no URI scheme, with the raw target |
| Headings | Level, text, slug and line. A slug is the lowercase text with one hyphen for each character that is not a letter or a digit |
| Counts | Words and characters of the body. A word is a segment of `QTextBoundaryFinder::Word` with a letter or a digit. A character is a segment of `QTextBoundaryFinder::Grapheme`. Reading time is the words divided by 200, rounded up |
| Preview | The first 50 words of the body as plain text. If the body has more words, the preview ends with `…` |

### `NoteIndex`

The index is one SQLite file, `<data>/index/<id>.sqlite`. A delete of the file loses nothing: the
next scan builds it again.

`NoteIndex` is synchronous. It opens its own connection, with a name of its own, on the thread
that creates it, and it works on that thread only. Phase 3 runs it on a worker thread.

SQLite keeps its default rollback journal, not WAL. So the index has no `-wal` or `-shm` file, and
`RepositoryRegistry::remove()` deletes all of it.

| Table | Columns |
|---|---|
| `notes` | `id`, `path`, `folder`, `file_name`, `title`, `note_id`. `created`, `modified`, `size`. `words`, `characters`, `preview`. `pinned`, `bookmarked` |
| `tags` | `note`, `tag`: the key from `comparisonKey()` |
| `tag_names` | `tag`: the key, `display`. A row keeps the first display form that the scan saw |
| `authors` | `note`, `author`: the key, `display` |
| `attributes` | `note`, `key`, `value` |
| `links` | `source`, `target`, `heading`, `resolved` (a note or null) |
| `headings` | `note`, `position`, `level`, `text`, `slug`, `line` |
| `notes_fts` | An FTS5 table with `title` and `body`, in Unicode form C. Tokenizer: `porter unicode61 remove_diacritics 2` |
| `words_fts` | The same text, for prefix terms: contentless, with `unicode61 remove_diacritics 2` and no porter |
| `settings` | `key`, `value`: the schema version and the settings that the rows of a note come from. When they change, a scan reads each note again |

unicode61 does not split the words of a script with no spaces, such as Chinese or Japanese. A
search there finds only the start of a run of text. Version 1 accepts that.

Scan:

1. Load the configuration with `RepositoryConfig::load()`. If the load fails, the scan fails with
   its error, and the index stays as it was.
2. Walk the repository through `NoteStore::list()`, one folder at a time. Skip each folder and
   file that `RepositoryConfig::isExcluded()` names.
3. For a file with a new size or a new time, read it, parse it and replace its rows.
4. Remove the rows of each file that is gone.
5. Resolve all links again and store the result in `links.resolved`.
6. Do the whole scan in one transaction.

An excluded file has no rows. That gives REPO-18: no tags, no backlinks, and links to it are
invalid.

If the scan cannot read a note, the note keeps its old rows, and `scan()` returns its path. If the
scan cannot list a folder, the scan still fails, and the index stays as it was.

The index also updates one note, after a save. It runs steps 3 and 5 for that note.

Queries:

- The notes of a folder, with a sort key and a direction. Pinned notes come first in each sort.
- The tags with their counts, the authors, and the values of an attribute.
- The backlinks and the headings of a note.
- A note by its path, and a note by its ID.
- A search.

Sort the notes in C++: `QCollator` for the title and the file name, numbers and times for the other
keys. The sort by open count takes the counts of `LocalState` as a parameter. SQLite cannot sort
with `QCollator`: the plugin keeps its copy of SQLite to itself, so the app cannot add a collation.

### `LocalState`

`LocalState` is a second SQLite file, `<data>/state/<id>.sqlite`. Its values are not in the note
files, so they are not in the index.

Phase 2 builds one table: the open count and the time of the last open of each note. The time
comes from the clock of the caller. Phase 3 reads the recent notes and the last opened note of
REPO-06 from this table. Phase 4 adds the navigation history with its pins. Phase 5 adds the
cursor position and the lock state of each note.

A rename or a move of a note must move its rows. `NoteStore` does not know `LocalState`: the
caller of the rename tells both.

### `LinkResolver`

Resolve in this order:

1. A target with a URI scheme is an outside link (LINK-10).
2. Decode percent codes with `QUrl::fromPercentEncoding()`, then entities as the parser does
   (LINK-09).
3. Try the whole target as a note, by the rules for a note below. A file name can hold a `#`, so
   this comes before the split of step 5.
4. If the target has no `#` and ends with `/`, it is a folder (LINK-05). The folder must hold a
   note of the index. A leading `/` resolves it from the root, and another path from the folder of
   the note.
5. If the target has a `#`, split it at the first `#` (LINK-06). If the part before the `#` is
   empty, the note is the note of the link. Else that part must resolve by the rules for a note.
   If the heading after the `#` is empty, the link opens the note with no heading. If both parts
   are empty, as in `[[#]]`, the link is invalid.
6. A target with no note and no folder is invalid (LINK-11).

The rules for a note:

- A target equal to a note ID gives that note (LINK-03).
- A target that ends with `/` gives no note.
- A target with a `/` is a path, and so is the target `..`. A `..` inside a name, as in `v1..v2`,
  makes no path. A path that starts with `/` resolves from the root, and another path from the
  folder of the note (LINK-02).
- Another target is a file name, with or without extension (LINK-01). For two notes with that
  name, take the one in the folder of the note, then the one with the fewest folders (Q-05).

Compare names and paths with `comparisonKey()`. A heading matches by its text or by its slug
(LINK-07).

### `SearchQuery`

- Put the text into Unicode form C, as the text of the index.
- Split the text at spaces. `OR` between two terms means either. A term with a leading `-` is
  excluded.
- An excluded term with no normal term before it is an error. Return the error. Do not send the
  query to SQLite.
- `term*` is a prefix query.
- `#tag` is a query on the table `tags`, with the key from `comparisonKey()`. It also finds the
  tags below it: `#travel` finds `#travel/italy`.
- `@name` is a query on the table `authors`, with the key.
- A term with `_`, `-` or `/` becomes a phrase of its parts.
- Put each term in double quotes for FTS5, and double each quote inside it.
- A folder limit includes the subfolders.
- The sort keys are those of SRCH-07. The default is the modification time, newest first.
- A result has the path, the title and a snippet from the FTS5 function `snippet()`.

## Steps

### Step 7: `MarkdownParser` and `Frontmatter`

Tests in `tests/tst_markdownparser.cpp` and `tests/tst_frontmatter.cpp`.

Remove `org` from the note extensions in `src/core/filenames.cpp`. Org files are not notes in
version 1.

| Test | Bug that it catches |
|---|---|
| `tagInCodeIsNotATag` | `#tag` inside a code block becomes a tag |
| `escapedHashIsNotATag` | `\#text` becomes a tag |
| `tagWithSpacesIsOneTag` | `#reading list#` gives the tag `reading` |
| `hexColorIsNotATag` | `#3A7BD5` shows in the tag list |
| `emailIsNotAnAuthor` | `a@b.com` gives the author `b` |
| `brokenFrontmatterStillGivesTheBody` | A note with a broken block does not open |
| `brokenFrontmatterNamesTheErrorLine` | The editor cannot mark the error |
| `frontmatterWithCrlfParses` | A file from Windows has no frontmatter |
| `amountsAreNotMathWithInlineMathOff` | `$5 and $6` becomes a formula |
| `oneTildeIsSubscriptAndTwoAreStrike` | `~text~` shows as struck text |
| `pipesGiveASpoiler` | `\|\|secret\|\|` shows its text with no spoiler |
| `htmlCommentGivesNothing` | `<!-- note to self -->` shows in view mode |
| `unknownHtmlTagKeepsItsText` | `<font>text</font>` shows nothing |
| `inlineHtmlTagGivesItsMark` | `<sup>2</sup>` shows the tag as text, or loses its mark |
| `entityInTextIsDecoded` | `&amp;` shows as `&amp;` in view mode and in the preview |
| `blockLinesMatchTheSource` | The lines of a block are off: after a frontmatter block or a definition, and for a fenced code block, an underlined heading, a table or a math block |
| `changeOfOneKeyKeepsAllOtherLines` | A pin rewrites the whole frontmatter block |
| `variableIsNotAFormula` | With inline math on, `${title}$` shows as a formula |
| `headingLinkIsNotATag` | `[[#Plans]]` gives the tag `Plans` |
| `tocAloneIsAContentsMarker` | `[TOC]` shows as text |
| `displayFormulaAloneIsAMathBlock` | A formula between two lines of `$$` shows as a paragraph |
| `mathBlockKeepsItsLineBreaks` | The lines of a math block show on one line |
| `styleBlockGivesNoTag` | The color `#fff` in a `<style>` block shows as a tag |
| `quotedItemKeepsItsComma` | `tags: [a, "b, c"]` gives the tags `"b` and `c"` |

### Step 8: `NoteMetadata`

Tests in `tests/tst_notemetadata.cpp`.

| Test | Bug that it catches |
|---|---|
| `frontmatterTitleWinsOverTheHeading` | The default title source takes the heading first |
| `titleFollowsTheTitleSource` | A title source gives the title of another source |
| `dateWithSeparatorsIsIgnored` | `date: 2026-03-05 09:15` is read as a date |
| `sixDigitsAreYearAndMonth` | A `date` of 6 digits gives no date |
| `previewOf51WordsEndsWithAnEllipsis` | A cut preview ends with no ellipsis |
| `previewOf50WordsHasNoEllipsis` | A full preview ends with an ellipsis |
| `slugHasOneHyphenForEachSymbol` | `A & B` gives `a-b`, and a link to `a---b` breaks |
| `commaStringGivesSeveralTags` | `tags: a, b` gives one tag |
| `excludedTagIsDropped` | A tag of `excluded_tags` shows in the attributes, also after a comma in `tags` or `keywords` |

### Step 9: `NoteIndex` and `LocalState`

Tests in `tests/tst_noteindex.cpp` and `tests/tst_repositoryconfig.cpp`.

| Test | Bug that it catches |
|---|---|
| `deletedDatabaseIsBuiltAgain` | After a delete of the index file, the list stays empty |
| `tagsThatDifferInCaseOrFormAreOneTag` | `#Travel` and `#travel`, or `#café` in two Unicode forms, are two tags |
| `tagShowsInItsFirstForm` | The display form of a tag changes with each scan |
| `excludedFileHasNoRows` | The tags of an excluded file stay in the attributes |
| `failedConfigurationLoadKeepsTheIndex` | A `config.json` that is not JSON empties the notes list |
| `outsideChangeUpdatesTheTitle` | Another app changes a note, and the list keeps the old title |
| `deletedFileLeavesTheIndex` | A note that is gone stays in the list |
| `openCountsSurviveARebuild` | A rebuild of the index sets each open count to zero |
| `noteOpenedLastComesFirstInTheRecentNotes` | The recent notes keep the order of the first opens |
| `pinnedNotesComeFirstInEachSort` | A pinned note goes down after a change of the sort key |
| `accentedTitleSortsWithItsLetter` | A sort by title puts `Émile` after `Zoe` |
| `renameMovesTheOpenCount` | A renamed note starts again from zero opens |
| `configurationChangeRereadsEachNote` | After a change of `excluded_tags`, `uid_regex` or the title source, an unchanged note keeps its old tags, ID or title |
| `corruptIndexIsBuiltAgain` | An index file that is not an SQLite database stops each open |
| `unreadableNoteDoesNotStopTheScan` | One note that cannot be read stops each scan, and new notes never enter the index |
| `noteInAnExcludedFolderIsExcluded` | The save of a note in a folder of `excluded_paths` puts the note in the index |

### Step 10: `LinkResolver` and backlinks

Tests in `tests/tst_linkresolver.cpp`.

| Test | Bug that it catches |
|---|---|
| `targetWithoutExtensionResolves` | `[[note]]` is invalid |
| `leadingSlashResolvesFromTheRoot` | `[[/folder/note]]` resolves from the folder of the note |
| `relativeTargetResolvesFromTheNoteFolder` | `../file.md` resolves from the root |
| `noteIdResolves` | A target equal to a note ID is invalid |
| `percentCodesResolve` | `[text](My%20note.md)` is invalid |
| `htmlEntitiesResolve` | A target with `&amp;` is invalid |
| `schemeLinkIsNotANoteLink` | `obsidian://x` counts as a note link |
| `linkToAnExcludedFileIsInvalid` | A link to an excluded file shows as valid |
| `sameNameTakesTheNearestNote` | Of two notes with one name, the link opens the far one |
| `headingMatchesByTextAndBySlug` | `[[note#My Heading]]` finds no heading |
| `backlinksHoldOnlyResolvedLinks` | A note with a broken link shows in the backlinks of another note |
| `dotsInANameAreNotAPath` | `[[Wait... what]]` and `[[v1..v2]]` resolve as paths, and are invalid |
| `hashInANoteNameResolves` | `[[C# basics]]` is invalid, with the heading ` basics` |
| `missingFolderIsInvalid` | `[[Nowhere/]]` opens a folder that does not exist |
| `emptyHeadingOpensTheNote` | `[[Budget#]]` is invalid |

### Step 11: `SearchQuery`

Tests in `tests/tst_searchquery.cpp`.

| Test | Bug that it catches |
|---|---|
| `twoWordsMustBothMatch` | `alpha beta` finds notes with one of the words |
| `orFindsEitherWord` | `alpha OR beta` looks for the word `OR` |
| `excludedTermIsLeftOut` | `alpha -beta` finds notes with `beta` |
| `excludedTermAloneIsAnError` | `-beta` gives an SQL error |
| `prefixFindsTheWordStart` | `alph*` finds nothing |
| `tagQueryIsNotSplit` | `#travel/italy` becomes three words |
| `tagQueryFindsTheTagsBelow` | `#travel` misses `#travel/italy` |
| `stemFindsCloseVariants` | `notes` does not find `note` |
| `queryWithoutAccentsFindsTheAccentedWord` | `cafe` does not find `café` |
| `folderLimitLeavesOutOtherFolders` | A search in the current folder finds notes of other folders |
| `quoteInATermDoesNotBreakTheQuery` | A term with `"` gives an SQL error |
| `indexFindsTheTextRightAfterASave` | A saved word is found only after a full scan |
| `snippetMarksTheMatchedWord` | A result shows no part of the note, or no mark on the matched word |
| `prefixFindsAWordLongerThanItsStem` | `organiz*` does not find "organization" |
| `orJoinsOnlyTwoSearchedTerms` | `x -draft & OR idea` leaves out the notes with `idea`, `alpha & OR beta` finds notes with one of the words, and `alpha OR -beta` looks for the word `or` |

## Traps

- md4c reads `~text~` as strikethrough with `MD_FLAG_STRIKETHROUGH` alone. With
  `MD_FLAG_SUBSCRIPTS` too, the result must be subscript. The test of step 7 makes sure of it.
- md4c refuses a wiki link destination of more than 100 bytes of UTF-8, in
  `md_resolve_bracket_wikilink()`. A longer `[[target]]` stays text.
- md4c removes the backslash of an escape. Only the source shows it.
- Qt links a private copy of md4c that the app cannot use. Use the submodule.
- A `QSqlDatabase` connection belongs to the thread that opened it. Give each connection its own
  name.
- Call `QSqlDatabase::removeDatabase()` only after each `QSqlDatabase` and `QSqlQuery` object of
  that connection is gone. Else Qt warns, and a test that fails on warnings fails.
- The SQLite plugin of the Android kit has FTS5 with the porter tokenizer. It was measured on the
  emulator on 2026-12-11, with SQLite 3.53.4.
- The porter stemmer knows English only. For other languages, close variants need the `*` query.
- A prefix query cannot use a porter table. The table holds stems, and `organiz*` finds no stem of
  "organization". Prefix terms go to `words_fts`, which has no porter.
- `QCollator` has no ICU in this Qt. On Android, bionic compares code points, so a sort by title
  gives Adam, Zoe, Émile. This was measured on the emulator. `accentedTitleSortsWithItsLetter`
  expects the failure on Android, and the Android phase fixes the sort.

## Out of scope

- All QML and all models for QML.
- Value of the view-mode variables, the contents list and the rendering. Phase 4.
- The interface of search and the tag narrowing of SRCH-05. Phase 6.
- Saved searches.

The owner took these out of version 1:

- Org files, `:ID:` drawers and Org-roam links.
- The task states `[-]`, `[!]`, `[?]` and `[>]`.
- The options of `[TOC]`.
- The comment form `%%text%%` and the spoiler form `>!text!<`.
- Images through `![[file]]`, and the map form `latlong:` (D8).
- HTML tags outside the inline list.

## Report back

- The final declarations of `MarkdownDocument` and its node types.
- The SQL of the schema.
- What md4c 0.6.0 gives for a wiki link of more than 100 bytes.
- The time of a scan of the test fixtures, as a first number for phase 9.
- Each difference from this plan, with its reason.
