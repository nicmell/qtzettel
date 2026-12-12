# Phase 6: search

## Goal

After this phase, the user can search the notes of a repository and narrow the results with
chips and tags. The models of `src/app/` share one owner of the workspace. This is step 23 of the
version 1 plan, with one step of clean-up before it.

## Before you start

- Phases 0 to 4 are merged, and phase 5 is in review. The facts of phases 3 to 5 that this phase
  uses are in this plan.
- The branch `phase-6-search` starts from the tip of phase 5, in the main checkout. The fixes of
  phase 5 come from `main`. Before each step, run `git fetch origin`. If `origin/main` has new
  commits, merge it, as "How a phase is built" in `plans/README.md` says.
- Decisions that apply: D5 and D15.
- Mockup: the drawing "Telefono, edit mode, ricerca, drawer destro" of the version 1 plan.
- `SearchQuery` and the search of `NoteIndex` come from phase 2. Read the report of that phase.
- Phases 3 and 4 give these requests for a search:
  - `Workspace::searchRequested(attribute, value)`: the value of an attribute that the user asked
    to search for.
  - `AttributeModel::search(row)` in the sidebar, which asks the workspace for that search. The
    sidebar lists the attributes in groups, tags included, each with its count.
  - `OpenNote::searchTag(tag)`, for a tag in view mode and in the right panel.
- Seven models of `src/app/` copy the `workspace` property, its connections and a load number
  `m_load`: `AttributeModel`, `BinModel`, `DestinationModel`, `NoteListModel`, the models of
  `notelinkmodels.h`, `RepositoryEditor` and `PickerModel` of phase 5. `SnippetModel` of phase 5
  copies the `workspace` property with no load number. `NoteLinkModel` already shares this code
  between two models.
- The sort keys of the notes list are `AppConfiguration::SortKey`: title, modified, created,
  words, file name and open count.
- Phase 5 gives the editor. The standard "Find" key of `NotePane.qml` opens the find of view mode,
  and find and replace in edit mode. Before any work that leaves or changes the open note,
  `Workspace::aboutToChangeNote` makes the editor save. So the open of a search result goes
  through `setNotePath`, as the notes list does.

## Requirements

| ID | Requirement | Note for version 1 |
|---|---|---|
| SRCH-02 | After the user presses Enter, the search must start. | Typed text alone starts nothing |
| SRCH-05 | In the notes list, each further tag search must narrow the current results. | |
| SRCH-06 | The user can limit search to the current folder. | The limit includes the subfolders |
| SRCH-07 | The user can sort results by date, title, word count, last modified time, open count or file name. Filter chips must narrow the results. | The sort keys of the notes list. Chips: see Q-15 |
| SRCH-09 | The user can search by attribute from the left drawer. | `AttributeModel::search()` |
| TAG-09 | A tap on a tag in a note must search for that tag. | `OpenNote::searchTag()` |
| TAG-10 | A tags screen must list all tags of the repository. | The tag group of the sidebar, with its counts. No page of its own |
| NAV-24 | A tap on a value of the attributes section must search for it. | |
| NFR-04 | Search must return results with no wait that the user notices. | Phase 10 measures it |

The query syntax is in the plan of phase 2.

## Design

### Types in `src/app/`

| Type | Role |
|---|---|
| `SearchController` | The query text, the filters, the sort key, and the state of the search |
| `SearchResultModel` | The results: path, title, snippet, tags and modification time |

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

Connect `Workspace::searchRequested` and `OpenNote::searchTag` here.

### Keys

- The standard "Find" key in the note pane stays the find in the note.
- Shift with the standard "Find" key puts the focus in the search field.
- Escape in the field closes the search.

## Steps

### Step 23a: one owner for the workspace of the models

Give the `workspace` property, its connections and the load number one owner, as `NoteLinkModel`
does for its two models. The seven models above, `SnippetModel` and the new model of step 23b use
it. The behavior does not change, so this step adds no test: the tests of the models stay green.

### Step 23b: search interface

Tests in `tests/tst_searchcontroller.cpp` and `tests/tst_app.cpp`.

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
| `searchAt390FitsTheWindow` | At the width of a phone, the chips push the results out of the window |

## Traps

- `SearchField` of Qt has `accepted()` for Enter, `activated(int)` for a pick from its suggestion
  list, and `searchTriggered()`. Use `accepted()`. Give it no suggestion model.
- The FTS5 function `snippet()` returns note text with the marks that the query gave it. Escape
  the text first, then turn the marks into bold tags.
- A search for a tag goes to the table of tags, not to the full-text table. The chips must use
  the same path, or their counts differ from the results.

## Out of scope

- A tags page, and the row of the tags that the results hold.
- Saved searches, and the long-press that saves a tag as a search.
- Calendar, gallery and citations.
- Search in the content of a note that is open. That is the find bar of phase 4.

## Report back

- The declarations of `SearchController`, its model and the owner of the workspace of step 23a.
- The time of a search on the largest test fixture, as a first number for phase 10.
- Each difference from this plan, with its reason.
- The surface that phase 7 uses: the new public types and their properties, the object names, the
  configuration keys.
