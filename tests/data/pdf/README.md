# PDF files of the tests

`QPdfWriter` makes no outline, no `/Rotate` and no password, so the tests of the PDF format read
these files. The tests make each other PDF file with `QPdfWriter` when they run.

| File | Content | How it was made |
|---|---|---|
| `outline.pdf` | 3 pages of 300 × 400 points. Page 2 has `/Rotate 90`. Page 1 has a link to page 3 and a link to `https://example.com/`. The outline has 4 entries | `python3 -I make-pdfs.py .` |
| `one-page.pdf` | 1 page with the text "Changed page" | `python3 -I make-pdfs.py .` |
| `marks.pdf` | 2 pages of 300 × 400 points, each with a red square of 60 points at (200, 40) from the bottom left. Page 2 has `/Rotate 90` | `python3 -I make-pdfs.py .` |
| `letters.pdf` | 1 page of 300 × 400 points with 100 lines of 100 times "a" | `python3 -I make-pdfs.py .` |
| `letters-and-one.pdf` | `letters.pdf` and a second page with one "a" | `python3 -I make-pdfs.py .` |
| `numbered.pdf` | 40 pages of 300 × 400 points, each with the text "Page n" | `python3 -I make-pdfs.py .` |
| `unsupported.pdf` | 1 page, with a security handler `/Unknown.Handler` that Qt PDF does not know | `python3 -I make-pdfs.py .` |
| `locked.pdf` | `outline.pdf` with the password "secret" | `swift lock.swift outline.pdf locked.pdf secret` |
| `locked-one-page.pdf` | `one-page.pdf` with the password "secret" | `swift lock.swift one-page.pdf locked-one-page.pdf secret` |

`lock.swift` uses PDFKit, so it runs on macOS only.
