# Phase 6: search

## Goal

After this phase, the user can search the notes of a repository, narrow the results with chips and
tags, and open a tags page. This is step 23 of the version 1 plan.

## Before you start

- Phases 0 to 3 are merged. Phase 4 is not needed, but its tag taps connect here.
- Decisions that apply: D5 and D15.
- Mockup: the drawing "Telefono, edit mode, ricerca, drawer destro" of the version 1 plan.
- `SearchQuery` and the search of `NoteIndex` come from phase 2. Read the report of that phase.

## Requirements

| ID | Requirement | Note for version 1 |
|---|---|---|
| SRCH-02 | After the user presses Enter, the search must start. | Typed text alone starts nothing |
| SRCH-05 | In the notes list, each further tag search must narrow the current results. | |
| SRCH-06 | The user can limit search to the current folder. | The limit includes the subfolders |
| SRCH-07 | The user can sort results by date, title, word count, last modified time, open count or file name. Filter chips must narrow the results. | Chips: see Q-15 |
| SRCH-09 | The user can search by attribute from the left drawer. | |
| TAG-09 | A tap on a tag in a note must search for that tag. | |
| TAG-10 | A tags screen must list all tags of the repository. | |
| NAV-24 | A tap on a value of the attributes section must search for it. | |
| NFR-04 | Search must return results with no wait that the user notices. | Phase 9 measures it |

The query syntax is in the plan of phase 2.

## Design

### Types in `src/app/`

| Type | Role |
|---|---|
| `SearchController` | The query text, the filters, the sort key, and the state of the search |
| `SearchResultModel` | The results: path, title, snippet, tags and modification time |
| `TagListModel` | All tags of the repository with their counts, for the tags page |

Filters of `SearchController`:

- A flag for the current folder.
- A list of tags. A note must have all of them.
- An author.
- One attribute with one value.

States: idle, running, results, and error with a message.

Each run has a number. The controller drops an answer with an old number.

### Interface

| Width | Where the search shows |
|---|---|
| 600 px and more | A `SearchField` in the toolbar of the list pane. The results take the place of the notes list. A close button gives the folder list back |
| Under 600 px | The search button opens a search page: back button, field, chips, count and sort, results |

- The search starts on the `accepted()` signal of the `SearchField`. Keep its `live` property
  off.
- Under the field, a row of chips: one checkable `Chip` for "Current folder", and one removable
  `Chip` for each tag filter.
- Then the tags that the results hold, as chips, at most eight. A tap adds that tag to the
  filters.
- Then the count of results and the sort menu.
- A result row has the title, the snippet and the date. The snippet shows the match in bold.
- A query error shows as a message under the field.
- A close of the search gives back the folder that was open before.

### Requests from other parts

| From | Behavior |
|---|---|
| A tag in a note, in the right panel or in the sidebar | With results on screen, the tag joins the filters. With no results on screen, a new search starts with that tag |
| An author | A new search with that author |
| A value of an added property in the sidebar | A new search with that attribute and value |

Phases 3 and 4 send these requests through `Workspace`. Connect them here.

### Tags page

`TagsPage.qml` lists all tags with their counts. A tag with `/` shows under its parent, with an
indent. A field at the top filters the list. A tap starts a search. The sidebar section "Tags"
gets a row that opens the page.

### Keys

- The standard "Find" key in the note pane stays the find in the note.
- Shift with the standard "Find" key puts the focus in the search field.
- Escape in the field closes the search.

## Step 23: search interface

Branch: `search`. Tests in `tests/tst_searchcontroller.cpp` and `tests/tst_app.cpp`.

| Test | Bug that it catches |
|---|---|
| `typedTextAloneStartsNoSearch` | Each typed character starts a search |
| `secondTagNarrowsTheResults` | A second tag replaces the first one |
| `removedChipWidensTheResults` | After the user removes a tag chip, the results stay narrow |
| `currentFolderChipLimitsTheResults` | With the chip on, notes of other folders show |
| `attributeValueFromTheSidebarStartsASearch` | A tap on a value in the sidebar does nothing |
| `tagTapInANoteStartsASearch` | A tap on a tag in view mode does nothing |
| `queryErrorShowsAMessage` | The query `-beta` shows an empty list with no reason |
| `snippetTextIsEscaped` | A note with `<b>` in its text shows bold text in the results |
| `oldAnswerIsDropped` | The slow answer of the first query replaces the results of the second |
| `closeGivesTheFolderBack` | After a close of the search, the list shows the root folder |
| `tagsPageShowsEachTagOnce` | `#Travel` and `#travel` are two rows |
| `searchAt390FitsTheWindow` | At the width of a phone, the chips push the results out of the window |

## Traps

- `SearchField` of Qt has `accepted()` for Enter, `activated(int)` for a pick from its suggestion
  list, and `searchTriggered()`. Use `accepted()`. Give it no suggestion model.
- The FTS5 function `snippet()` returns note text with the marks that the query gave it. Escape
  the text first, then turn the marks into bold tags.
- A search for a tag goes to the table of tags, not to the full-text table. The chips must use
  the same path, or their counts differ from the results.

## Out of scope

- Saved searches, and the long-press that saves a tag as a search.
- Calendar, gallery and citations.
- Search in the content of a note that is open. That is the find bar of phase 4.

## Report back

- The declarations of `SearchController` and its models.
- The time of a search on the largest test fixture, as a first number for phase 9.
- Each difference from this plan, with its reason.
