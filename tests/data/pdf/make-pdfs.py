#!/usr/bin/env python3
"""Writes the PDF files of README.md into the folder of the first argument."""

import sys
from pathlib import Path

FONT = b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"


def text(lines):
    """A content stream: each line of Helvetica at 18 points, from (40, y)."""
    ops = [b"BT /F1 18 Tf"]
    for y, line in lines:
        ops.append(b"1 0 0 1 40 %d Tm (%s) Tj" % (y, line.encode()))
    ops.append(b"ET")
    body = b"\n".join(ops) + b"\n"
    return b"<< /Length %d >>\nstream\n%s\nendstream" % (len(body), body)


def page(contents, extra=b""):
    return (b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 300 400] /Contents %d 0 R "
            b"/Resources << /Font << /F1 3 0 R >> >>%s >>" % (contents, extra))


def write(path, objects, trailer=b""):
    """Objects are numbered from 1. Object 1 is the catalog. `trailer` goes into the
    dictionary of the trailer."""
    out = bytearray(b"%PDF-1.4\n")
    offsets = []
    for number, body in enumerate(objects, start=1):
        offsets.append(len(out))
        out += b"%d 0 obj\n%s\nendobj\n" % (number, body)
    xref = len(out)
    out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objects) + 1)
    for offset in offsets:
        out += b"%010d 00000 n \n" % offset
    out += b"trailer\n<< /Size %d /Root 1 0 R%s >>\nstartxref\n%d\n%%%%EOF\n" % (
        len(objects) + 1, trailer, xref)
    path.write_bytes(bytes(out))


def outline(path):
    write(path, [
        # 1 to 3: catalog, pages, font
        b"<< /Type /Catalog /Pages 2 0 R /Outlines 10 0 R >>",
        b"<< /Type /Pages /Kids [4 0 R 5 0 R 6 0 R] /Count 3 >>",
        FONT,
        # 4 to 6: the pages. The second one has /Rotate 90.
        page(7, b" /Annots [15 0 R 16 0 R]"),
        page(8, b" /Rotate 90"),
        page(9),
        # 7 to 9: their text
        text([(340, "First page"), (300, "Go to the third page"),
              (260, "Open the web page")]),
        text([(340, "Second page"), (300, "Turned a quarter")]),
        text([(340, "Third page"), (200, "Middle of the third page"),
              (60, "Bottom of the third page")]),
        # 10 to 14: the outline, with a child under its last entry
        b"<< /Type /Outlines /First 11 0 R /Last 13 0 R /Count 4 >>",
        b"<< /Title (First page) /Parent 10 0 R /Next 12 0 R /Dest [4 0 R /XYZ 0 400 0] >>",
        b"<< /Title (Turned page) /Parent 10 0 R /Prev 11 0 R /Next 13 0 R "
        b"/Dest [5 0 R /XYZ null null null] >>",
        b"<< /Title (Middle of the third page) /Parent 10 0 R /Prev 12 0 R "
        b"/First 14 0 R /Last 14 0 R /Count 1 /Dest [6 0 R /XYZ 0 220 0] >>",
        b"<< /Title (Bottom of the third page) /Parent 13 0 R /Dest [6 0 R /XYZ 0 80 0] >>",
        # 15 and 16: the links of the first page
        b"<< /Type /Annot /Subtype /Link /Rect [36 294 220 318] /Border [0 0 0] "
        b"/Dest [6 0 R /XYZ 0 220 0] >>",
        b"<< /Type /Annot /Subtype /Link /Rect [36 254 200 278] /Border [0 0 0] "
        b"/A << /S /URI /URI (https://example.com/) >> >>",
    ])


def one_page(path):
    write(path, [
        b"<< /Type /Catalog /Pages 2 0 R >>",
        b"<< /Type /Pages /Kids [4 0 R] /Count 1 >>",
        FONT,
        page(5),
        text([(340, "Changed page")]),
    ])


def marks(path):
    """Two pages, each with a red square at (200, 40), 60 points wide. The second page has
    /Rotate 90."""
    square = b"1 0 0 rg 200 40 60 60 re f\n"
    stream = b"<< /Length %d >>\nstream\n%s\nendstream" % (len(square), square)
    write(path, [
        b"<< /Type /Catalog /Pages 2 0 R >>",
        b"<< /Type /Pages /Kids [4 0 R 5 0 R] /Count 2 >>",
        FONT,
        page(6),
        page(6, b" /Rotate 90"),
        stream,
    ])


def letters(path, one_more=False):
    """One page with 100 lines of 100 times "a", in Helvetica at 3 points. With one_more, a
    second page with one "a"."""
    ops = [b"BT /F1 3 Tf"]
    for row in range(100):
        ops.append(b"1 0 0 1 20 %.1f Tm (%s) Tj" % (390 - row * 3.5, b"a" * 100))
    ops.append(b"ET")
    body = b"\n".join(ops) + b"\n"
    kids = b"[4 0 R 6 0 R]" if one_more else b"[4 0 R]"
    objects = [
        b"<< /Type /Catalog /Pages 2 0 R >>",
        b"<< /Type /Pages /Kids %s /Count %d >>" % (kids, 2 if one_more else 1),
        FONT,
        page(5),
        b"<< /Length %d >>\nstream\n%s\nendstream" % (len(body), body),
    ]
    if one_more:
        objects += [page(7), text([(340, "a")])]
    write(path, objects)


def numbered(path, count=40):
    """`count` pages, each with the text "Page <n>" from 1."""
    kids = b" ".join(b"%d 0 R" % (4 + 2 * index) for index in range(count))
    objects = [
        b"<< /Type /Catalog /Pages 2 0 R >>",
        b"<< /Type /Pages /Kids [%s] /Count %d >>" % (kids, count),
        FONT,
    ]
    for index in range(count):
        objects += [page(5 + 2 * index), text([(340, "Page %d" % (index + 1))])]
    write(path, objects)


def unsupported(path):
    """One page, protected by a security handler that is not the standard one."""
    write(path, [
        b"<< /Type /Catalog /Pages 2 0 R >>",
        b"<< /Type /Pages /Kids [4 0 R] /Count 1 >>",
        FONT,
        page(5),
        text([(340, "Protected page")]),
        b"<< /Filter /Unknown.Handler /V 1 /Length 40 >>",
    ], trailer=b" /Encrypt 6 0 R /ID [<00112233445566778899AABBCCDDEEFF> "
                b"<00112233445566778899AABBCCDDEEFF>]")


folder = Path(sys.argv[1])
outline(folder / "outline.pdf")
one_page(folder / "one-page.pdf")
marks(folder / "marks.pdf")
letters(folder / "letters.pdf")
letters(folder / "letters-and-one.pdf", one_more=True)
numbered(folder / "numbered.pdf")
unsupported(folder / "unsupported.pdf")
