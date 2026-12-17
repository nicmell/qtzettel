# CSV files in QtZettel

This file is the contract of the CSV module. Phases 13 and 15 build it. The functional
specification of Table Tool, in this folder, is its source. Where the two files disagree, this file
is right. A coder does not need the specification.

The codes `RF-nn`, `NC-nn` and `Tnn` are the codes of the specification.

## Why the specification changes

Table Tool edits one file on one computer. QtZettel keeps its files in a Git repository, which
merges line by line and syncs between devices. In a merge, the local lines win where both sides
changed the same lines (`mergeCommit` in `src/core/gitrepository.cpp`).

The specification writes the whole file at each save: quotes around each field in the two styles with
quotes, LF line ends, no last line end, and numbers in a new form. This table gives what that does to Git. The file has
1,000 rows and 6 columns, as Excel writes it. The measures are from 2026-12-16, with `git` on a
scratch repository.

| State | Save rule of the specification | Save rule of this file |
|---|---|---|
| One cell changes | 1,001 lines of 1,001 change | 1 line changes |
| A save with no edit | 1,080 cells of 6,000 get another text, such as `00012` to `12` | No byte changes |
| Device A changes row 100, device B changes row 800 | The change of A is lost, with no message | Both changes stay |
| A and B change rows 100 and 101 | The change of A is lost | The change of A is lost |
| A and B change two cells of one row | The change of A is lost | The change of A is lost |
| A and B each add one row at the end | The row of A is lost | The row of A is lost |

So the save rule alone is not enough. The last three rows need a merge that knows the rows of a
table. The section "Merge of two devices" gives it.

## What changes

| Rule of the specification | In QtZettel | Reason |
|---|---|---|
| RF-04, RF-09, NC-01: a number gets a canonical form | A cell keeps the text of the file. The number only sets the alignment, the score of the detection and the decimal change of "Convert…" | A postal code, an item code and a phone number lose digits |
| RF-12: the titles are not editable | With "Header" on, the user can rename a column | The header is a line of the file like the others |
| RF-20, RF-79, NC-10: the format bar goes off after an edit or a save | The bar is always active. A change of format saves first, then reads the file again | With the automatic save, the bar would always be off |
| RF-29: any file opens as CSV | Only `.csv` and `.tsv` | The app has other formats |
| RF-25: "Copy" and "Delete" need a selection | With no selection, they take the current cell, its row or its column | On a touch screen, one tap is enough |
| RF-32: the detection reads the language of the system | The detection reads only the bytes of the file | Two devices with different languages must read one file in one way |
| RF-32, RF-33: 18 encodings, no byte order mark | UTF-8, UTF-16, UTF-32, Windows-1252 and ISO-8859-1. A byte order mark decides | D32 of the plan |
| RF-35: a record with more fields than the first one adds nothing, and equal records add 5, also with one field | Each record adds its fields. The 5 are for records of two or more fields | With the score of the specification, its own test T05 opens as one column: `;` gets 10 and `,` gets 8 |
| RF-39: NEL, LS and PS end a line | Only LF, CR LF and CR end a line | Git and the other CSV programs do not split there. A pasted U+2028 would break a row |
| RF-43, NC-04: a stray quote in a quoted field drops out | It is an error of reading | The grid would show a text that is not in the file |
| RF-88: a save fills the short rows | Only an edited row gets more fields | An untouched line must not change |
| RF-58, RF-64, RF-72: drag of rows, of columns and to other apps | Commands that move a row or a column | A drag fights with the scroll on a touch screen |
| RF-67, RF-68, NC-09: copy and paste use the decimal sign of the system | Copy gives the text of the cells. Paste takes the text as it is | Two devices with different regions would write two forms |
| RF-76: Save, Save As, Revert, versions | Automatic save, as for notes. The history is in Git | One way to save in the app |
| RF-78, NC-06: edits are possible on a file with an error | The file is read-only until a format reads it | A save would write only the rows before the error |
| RF-89, RF-90, RF-91, RF-93: each save writes the file in one form | An untouched record keeps its bytes. An untouched field of an edited record keeps its text | The table above |
| RF-92, NC-08: with no quotes, a value with a separator breaks the row | The app refuses the value and says why | The file would not read back |
| NC-05: "Header" of "Convert…" has no effect | It works: off leaves the line of titles out | It is a defect of the original |

## Terms

| Term | Meaning |
|---|---|
| Record | One row of the file with its line end. A quoted field can hold a line break, so a record can take several lines |
| Field | The text between two separators, as in the file, with its quotes |
| Value | The text that a field stands for, which the grid shows |
| Format | Encoding, separator, quote style, decimal sign and header |

## Format

| Part | Values | New table |
|---|---|---|
| Encoding | UTF-8, UTF-16 LE, UTF-16 BE, UTF-32 LE, UTF-32 BE, Windows-1252, ISO-8859-1 | UTF-8, no byte order mark |
| Separator | `,` `;` tab `\|` | `,` |
| Quote style | `""`: quotes, and two quotes for one. `\"`: quotes, and a backslash before a quote or a backslash. `none`: no quotes | `""` |
| Decimal sign | `.` `,` | `.` |
| Header | on, off | off |

### Detection

The detection uses the bytes of the file and nothing else.

1. Encoding: a byte order mark decides. Look for the mark of UTF-32 before the mark of UTF-16. With
   no mark: UTF-8 if the bytes are valid, else Windows-1252 if the file has none of the bytes 81, 8D,
   8F, 90 and 9D, else ISO-8859-1.
2. Separator, quote style and decimal sign: give a score to each candidate on the first 5 records.
   The highest score wins. With equal scores, the first candidate of the table wins. If each score
   is 0, candidate 1 wins.
3. Header: on if the records of step 2 all have the same number of fields, and the first record
   has no number and no empty value.

| # | Separator | Quotes | Decimal |
|---|---|---|---|
| 1 | `,` | `""` | `.` |
| 2 | `,` | `\"` | `.` |
| 3 | `,` | `none` | `.` |
| 4 | `;` | `""` | `,` |
| 5 | `;` | `\"` | `,` |
| 6 | `;` | `none` | `,` |
| 7 | tab | `""` | `.` |
| 8 | tab | `none` | `.` |
| 9 | tab | `""` | `,` |
| 10 | tab | `none` | `,` |
| 11 | `,` | `""` | `,` |

The score of a candidate is 0 if these records give an error. Else it is the sum of:

- the number of records, at most 5
- for each record after the first: its number of fields
- 5, if all the records have the same number of fields, and that number is 2 or more
- the number of values that are numbers, at most 5

If a candidate with the style `""` or `\"` reads these records with no error, and one of its quoted fields
holds the separator or a line end, each candidate with the style `none` and the same separator gets 0. Else a
file as Excel writes it, with a comma inside quotes in each row, opens with the style `none` and its cells
split: the fields that `none` adds are more than the 5 for equal records. C12 still gives `none`, because
`""` has an error there.

Decided by the lead on 2026-12-17.

The candidates read the first 1,048,576 UTF-16 units of the decoded text at most. A record that this limit
cuts does not count. In that record, only an error at the end of the cut text gives no error, such as a quote
that is not closed: after an error, a reader cannot tell where the record ends. The encoding looks at the
whole file.

The app never detects `|`. The user sets it.

A value is a number if, with no spaces at its ends, it has an optional sign, then digits with at
most one decimal sign and at least one digit, then an optional exponent (`e` or `E`, an optional sign
and digits). A separator of thousands, a currency or a `%` makes it text.

Example: `Nome;Importo;Data`, `Rossi;12,50;2024-01-03`, `Bianchi;7,00;2024-02-11`. The candidates with
`,` get 7, the candidates with a tab get 5, and candidates 4 to 6 get 16. Candidate 4 wins, with the
header on. The grid shows `12,50` and `7,00`.

### Format that the user sets

If the user changes the format in the bar, `LocalState` keeps the format of that file on this
device. The next open uses it. If the kept format gives an error, the detection runs again. A rename
or a move in the app keeps it, as for the state of the editor.

## Reading

- LF, CR LF and CR end a record outside quotes. A line end at the end of the file makes no more
  records. An empty line is a record with one empty field. An empty file is one record with one
  empty field and no line end.
- A separator just before a line end makes a last empty field.
- With the style `none`, each character that is no separator and no line end is literal.
- With the other styles, a field is quoted if its first character is `"`. It goes on to its closing
  quote, and can hold separators and line ends. The closing quote stands before a separator, a line
  end or the end of the file.
- Style `""`: two quotes stand for one. A single quote that does not close the field is an error.
- Style `\"`: a backslash makes the next character literal. A quote that does not close the field,
  or a backslash at the end of the file, is an error.
- In a field with no quotes, a `"` is an error, and a backslash is literal.
- Records can have different lengths. The grid has as many columns as the longest record. The
  missing cells are empty.
- With "Header" on, the first record gives the titles. A column with no title shows its letter: `A`
  to `Z`, then `AA`, `AB` and so on, by position. With "Header" off, each column shows its letter.

| Error | State | Message |
|---|---|---|
| E1 | The encoding does not decode the file | "The encoding does not match the file. Choose another encoding" |
| E2 | A quote is not closed, or is not valid | "Row 14, column 3: the quote is not closed. Choose another format to edit the file" |
| E3 | A quote in a field with no quotes | "Row 14, column 3: a quote inside a field. Choose another format to edit the file" |

At an error, the reading stops. The grid shows the complete records before it, read-only. The format
bar stays active. The row number counts the records of the file from 1, with the header.

With E1, the grid shows no rows: the encoding decodes the whole file before the reading, so no record
comes before the error.

Decided by the lead on 2026-12-17.

A file is also read-only if its encoding does not give back its bytes, as Q-36 says for notes. A
file over 50 MiB does not open: the view shows its size and "Show in Finder". GitHub warns from that
size on.

## Editing and writing

The table holds its records as the text of the file. These rules keep the bytes:

1. A file with no edit gives back its bytes, for each format.
2. An edit of one cell replaces one field of one record. The other fields of the record keep their
   text. The other records keep their bytes.
3. A new field text has quotes only if the value needs them: it holds the separator, a quote, a CR,
   a LF, or a space at an end. An empty value has no quotes.
4. If the old field had quotes, the new field has quotes too, also with an empty value. A file with
   quotes around each field keeps its form.
5. An edit after the end of a short record adds empty fields to that record only.
6. A record that is not the last one has a line end. If it had none, it takes the one of the nearest record
   before it that has one, else of the nearest one after it, else LF. An empty last record takes a line end
   by this rule too, unless it is the only record: else the file ends with the line end of the record
   before it, and the record is gone at the next read. An empty record that ends with LF after a record
   that ends with CR gets CR LF: a CR and a LF in a row are one line end.

   Decided by the lead on 2026-12-17.
7. A new record takes its line end by rule 6, also at the end of the file. So the first new row after a
   last record with no line end changes two lines, and the next one changes one line.
8. The byte order mark and the encoding stay.

The table refuses a value that it cannot write, and the grid keeps the old one:

| Value | Message |
|---|---|
| With the style `none`: it holds the separator or a line end | "This file has no quotes, so a cell cannot hold ;" |
| A character that the encoding does not have | "Western (Windows 1252) cannot write 中. Convert the file to UTF-8 first" |

So the table can always be saved.

A command works on the selected rows or columns. With no selection, it works on the row or the column of
the current cell. With no current cell, the table says what happens. A command first puts the text of an
open cell into the table. If the table refuses that text, the command does nothing.

| Command | Effect on the file | With no current cell |
|---|---|---|
| Edit a cell | One record changes | Not active |
| Clear, with the Delete key | The cells become empty. No record goes away | Not active |
| Add a row above, before the first row of the selection | One record more, with an empty field for each column | The new row is the first one |
| Add a row below, after the last row of the selection | The same | The new row is the last one |
| Delete rows | These records go away. The last record of a file cannot go away | Not active |
| Move rows up or down by one | Only these records change their place | Not active |
| Paste one value, with no selection | The current cell gets the value | The same as more values |
| Paste more values, or with a selection | The rows of the clipboard become new records after the last selected row. With a selection of columns, after the row of the current cell. Values after the last column make new columns | The new rows are the last ones |
| Add a column left or right | See below | The new column is the first one or the last one |
| Delete columns | See below. One column must stay | Not active |
| Move columns left or right by one | See below | Not active |
| Rename a column | The first record changes. Only with "Header" on | Not active |

- A new column at place k changes each record that has k-1 fields or more. A shorter record stays as it
  is. The first place is 1.
- A delete of column k changes each record that has k fields or more.
- A move of a column gives each record the same cells in the new order. A short record gets only the empty
  fields that this needs.

After an add, the new row or column is selected. After a delete of columns, the column at the place
of the first deleted one is selected, or the last one.

Undo and redo cover each command. An undo of a delete puts each row back at its place and selects
it. The history ends when the app reads the file again.

Copy takes the selected rows, or each row of the selected columns, or the current cell. Cut is Copy, then
Clear. Fields go apart with tabs and rows with LF. A tab or a line end in a value becomes a space. Paste
splits the text at tabs and line ends, and takes quotes as they are. A line end at the end of the text makes
no row, so `p⇥q↵` adds one row.

Decided by the lead on 2026-12-17: the paste with a selection of columns, and the line end at the end of
the text.

## Save

- The save is the automatic save of the app, with its pause. It uses `FileStore`: the check for an
  outside change and the conflict copy are the same as for notes.
- A change of format, a switch to another file, a sync and a close of the window commit the open
  cell and save first.
- An outside change of the file with no unsaved edit reads the file again. The current cell stays,
  if it still exists.

## Merge of two devices

A sync merges a CSV file that both sides changed by records, not by lines. `CsvFileMerge` does it
on the bytes of three versions: the common ancestor, the local file and the remote file. It gives a
merged file, or the answer "keep both files". Then the local file stays, and the remote file becomes a
conflict copy next to it: `expenses (conflict 2026-12-16 101502).csv`.

A change is a run of records of the ancestor that one side replaced, with the records that took its place.
A change can add records and replace none. Two records are equal if their text without the line end is
equal.

1. Run the detection on each version. If a version has an error, or another encoding, separator or quote
   style than the ancestor, keep both files.
2. Find the changes of each side.
3. Keep both files if one side has one of these, and the other side has a change of any kind:
   - Its first record has another number of fields than in the ancestor, or two or more other values. A
     column moved, or many titles changed.
   - It has a new or changed record with a number of fields that no record of the ancestor has.
   - A record that it removed is at another place too. A row moved.
4. Two changes overlap if they replace one record of the ancestor together, if one adds records inside the run of
   the other, or if both add records at one place. Two changes that only touch do not overlap. The
   changes that overlap, also through a third one, make a part.
5. A change that overlaps with none goes into the result.
6. In a part, take the first line that applies:
   - Both sides have the same records there: take them.
   - Both sides only add records: take the local ones, then the remote ones that are not among the local
     ones. Count equal records: two remote ones and one local one give two.
   - Each change of both sides there puts in as many records as it removes, so that each record of a side
     stands for the record of the ancestor at its place: go record by record. If one side left the record
     as it was, take the other side. If both changed it, and it has the same number of fields in the three
     versions, go field by field, and take the change of each side. If both sides gave one field two
     different values, keep both files.

     Decided by the lead on 2026-12-17.
   - Else keep both files. For example, one device deletes a row and the other one changes it.
   If both devices added a file with the same name and other bytes, there is no ancestor: keep both files.
7. The line ends follow rule 6 of "Editing and writing". The last record has a line end if the local file has
   one there.

So a merge never loses a text with no conflict copy. A model of these rules in Python ran on 180,000 random
pairs of changes on 2026-12-16: it lost no text. In 2 pairs, both devices moved and changed one row, and both
versions of the row stayed, as two rows. In tables of 40 to 60 rows with edits, new rows and deletes,
5 in 100 pairs gave a conflict copy.

The merge of notes does not change.

## Convert

"Convert…" writes a copy of the table in another format into the same folder. The open file does not
change. It is not active while the file has an error.

- The dialog has the parts of the format and a file name. It starts with UTF-8, `,`, `""`, `.` and
  the header of the file. The name is `<name>-converted.csv`. A name in use is refused.
- If the decimal sign changes, only the sign changes in the cells that are numbers: `2.50` becomes
  `2,50`. With "Header" on in the open file, the titles keep their decimal sign: they are not cells of
  numbers.

  Decided by the lead on 2026-12-17.
- A copy in UTF-16 or UTF-32 starts with a byte order mark: rule 1 of the detection finds these
  encodings only by their mark. A copy in UTF-8 has no mark.

  Decided by the lead on 2026-12-17.
- Quotes go only where a value needs them. Each record has the same number of fields. Each record
  ends with LF, the last one too.
- If a value does not fit the format or the encoding, the app writes nothing, and names the first
  cell.

## New table

"New table" makes a file with one record of three empty fields, `,,` and LF, with the extension
`.csv`. The grid shows the columns A, B and C and one row.

## Facts for the index

| Fact | Value |
|---|---|
| Title | The file name with no extension |
| Preview | "5 columns, 214 rows". With an error: the size of the file |
| Text for the search | The values with a space between them, at most 1 MiB of text |
| Links, tags, headings, words | None |

A file over 16 MiB gets its title only.

## Acceptance criteria

Each criterion is a test of phase 13 or 15. "Open" reads with the detection. "Read" reads with the
format that the row names. `↵` is LF, `⇥` is a tab.

| ID | Source | Input | Result |
|---|---|---|---|
| C01 | T01 | Open `a,b,c↵1,2,3↵4,5,6` | `,` `""` `.` UTF-8, header on, 2 rows and 3 columns, numbers to the right |
| C02 | T02 | Open the example of "Detection" | `;` `""` `,`, header on. The cells show `12,50` and `7,00` |
| C03 | T03 | Open `x⇥y↵1.5⇥2.5` | Tab, `.`, header on |
| C04 | T04 | Open `1,nome↵2,Anna↵3,Bruno` | Header off |
| C05 | T05 | Open a first record with 2 fields and the next ones with 3 | Header off, 3 columns |
| C40 | RF-35 | Open `a,b↵1,2,3↵4,5,6` | `,` with 14 points, and each `;` and tab with 5 |
| C06 | T06 | Open a file with the byte E8 that is not valid UTF-8 | Windows-1252, the cell shows `è` |
| C07 | new | Open a UTF-8 file with a byte order mark, as Excel writes it | The first title has no invisible character, and a save keeps the mark |
| C08 | new | Open a UTF-16 LE file with a mark | The cells show the text, and a save with no edit gives the same bytes |
| C09 | T08 | Read `1↵2↵↵↵5↵6↵` with `,` and no header | 6 rows, rows 3 and 4 have one empty cell |
| C10 | T09 | Read `"a""b",c` with `""` | `a"b` and `c` |
| C11 | T10 | Read `"a\"b",c` with `\"` | `a"b` and `c` |
| C12 | T11 | Open `x,y↵"abc,1` | Style `none`, cells `"abc` and `1` |
| C13 | T12 | The file of C12, then the style `""` and no header | Error E2, only the row `x`, `y`, read-only |
| C14 | T13 | Read `ab"c,d` with `""` | Error E3 |
| C15 | T14 | Read `"a",b` with `none` | `"a"` with its quotes, and `b` |
| C16 | NC-04 | Read `"a"b",c` with `""` | Error E2 |
| C17 | T15 | Open a file with CR LF | No CR in a value |
| C18 | RF-39 | Read `a b` with U+2028 between `a` and `b` | One row |
| C19 | NC-02 | Read and write each file of C01 to C18 with no edit | The same bytes |
| C20 | T16 | In a CR LF file with the codes `007` and `2.50`, change one cell | Only that line differs, and it keeps CR LF, `007` and `2.50` |
| C21 | new | Change a cell of `"1","a b","3"` | The other fields keep their quotes, and the new field has quotes |
| C22 | NC-08 | With the style `none` and `;`, type `a;b` in a cell | The table refuses it, and the cell keeps its value |
| C23 | T18 | In a Windows-1252 file, type `中`. Then convert a UTF-8 file with `中` to Windows-1252 | The table refuses it. "Convert…" names the cell, and nothing is written |
| C24 | RF-52 | In a file where row 2 has 1 field of 3, change the cell in column 3 of row 2 | Row 2 has 3 fields, the other short rows do not change |
| C25 | new | Add a row to a file with no last line end, then another one | The second add changes one line |
| C26 | T19 | Rows 2 and 3 are selected, add a row below | The new row is row 4, and it is selected |
| C27 | T20 | 3 columns, no header, no selection and no current cell, add a column left | The new column is first, the letters are `A` to `D` |
| C28 | T21 | 30 columns, no header | Column 27 is `AA`, column 30 is `AD` |
| C29 | T22 | Copy a row with the value `a⇥b` | The clipboard has `a b` in that place |
| C30 | T23 | 2 columns, paste `p⇥q⇥r` with no selection and no current cell | A new last row, a third column, the new row is selected |
| C31 | T24 | Delete rows 3 and 5, then undo | They are at rows 3 and 5 again, and they are selected |
| C32 | T26 | Edit a cell, then change the separator in the bar at once | The edit is in the file, the grid shows the new reading, undo is off |
| C33 | T17 | Convert `x,y↵1,2.50` to `;` and the decimal `,` | A copy `x;y↵1;2,50↵`. The open file does not change |
| C34 | T27 | Make a new table | `A`, `B`, `C`, one row, the file holds `,,↵` |
| C35 | new | A changes row 100, B changes row 101, both sync | Both changes are on both devices |
| C36 | new | A and B change two cells of one row that is not the first one | The row has both changes |
| C37 | new | A and B each add one row at the end | Both rows are in the file |
| C38 | new | A changes a cell, B deletes a column | The local file stays, the remote file is a conflict copy |
| C39 | new | A quoted field holds a line break, and both devices change other fields of that record | The record stays whole |
| C41 | new | A and B change one cell in two ways | A conflict copy |
| C42 | new | A changes row 2, B deletes row 3 | Row 2 has the change, row 3 is gone |
| C43 | new | A changes a row, B deletes it | A conflict copy |
| C44 | new | A moves a row, B changes another row | A conflict copy |
| C45 | new | The last record has no line end. A changes it, B adds a row after it | Two records, not one |
| C46 | new | A renames the file and changes row 2, B changes row 3 | One file with the new name and both changes |
| C48 | new | A and B each add a file `data.csv` with other rows | A conflict copy |
| C47 | new | In a short record of 1 field of 3, add a column after column 3 | That record does not change |

T07 (GBK) and T25 (the format bar goes off) have no criterion: their rules are not in QtZettel.

## Not in version 2

Sort, filter, formulas, search and replace in the grid, freeze of columns, types that the user sets,
custom separators, drag of rows and columns, and the other 10 encodings of the specification.
