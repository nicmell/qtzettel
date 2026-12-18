#include "csvfilemerge.h"

#include "csvdetector.h"
#include "csvencoding.h"
#include "csvformat.h"
#include "csvreader.h"

#include <QByteArrayView>
#include <QHash>
#include <QList>
#include <QSet>
#include <QSpan>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <algorithm>
#include <array>
#include <optional>
#include <ranges>
#include <utility>

namespace {

constexpr qsizetype maxDifference = 20000;

// A record of a version, as a place in its decoded text.
struct Record {
  qsizetype start = 0;
  qsizetype length = 0;
  qsizetype lineEndLength = 0;
  qsizetype fieldCount = 0;
};

// A version of the file, read in the format of its detection.
struct Version {
  CsvFormat format;
  QString text;
  bool byteOrderMark = false;
  QList<Record> records;
};

QStringView textOf(const Version &version, qsizetype record) {
  const Record &found = version.records.at(record);
  return QStringView(version.text).sliced(found.start, found.length);
}

// A record of the merged file.
struct Piece {
  QStringView text;
  QStringView lineEnd;
};

Piece pieceOf(const Version &version, qsizetype record) {
  const Record &found = version.records.at(record);
  const QStringView text(version.text);
  return {.text = text.sliced(found.start, found.length),
          .lineEnd =
              text.sliced(found.start + found.length, found.lineEndLength)};
}

// None for a version with an error, or one whose text does not give its
// bytes back.
std::optional<Version> readVersion(QByteArrayView bytes) {
  const CsvFormat format = detectCsvFormat(bytes);
  CsvText decoded = decodeCsv(bytes, format.encoding);
  if (!decoded.valid) {
    return std::nullopt;
  }
  const auto encoded =
      encodeCsv(decoded.text, format.encoding, decoded.byteOrderMark);
  if (!encoded || QByteArrayView(*encoded) != bytes) {
    return std::nullopt;
  }
  Version version{.format = format,
                  .text = std::move(decoded.text),
                  .byteOrderMark = decoded.byteOrderMark,
                  .records = {}};
  CsvReader reader(version.text, format.separator, format.quotes);
  while (const std::optional<CsvRecord> record = reader.next()) {
    version.records.append({.start = record->start,
                            .length = record->length,
                            .lineEndLength = record->lineEndLength,
                            .fieldCount = record->fields.size()});
  }
  if (reader.error()) {
    return std::nullopt;
  }
  return version;
}

// Rule 1 of the merge.
bool sameShape(const Version &ancestor, const Version &side) {
  return side.format.encoding == ancestor.format.encoding &&
         side.format.separator == ancestor.format.separator &&
         side.format.quotes == ancestor.format.quotes;
}

// The fields of one record, with their quotes. An empty record has one empty
// field.
std::optional<QList<QStringView>> fieldsOf(QStringView record,
                                           const CsvFormat &format) {
  if (record.isEmpty()) {
    return QList<QStringView>{record};
  }
  CsvReader reader(record, format.separator, format.quotes);
  const std::optional<CsvRecord> found = reader.next();
  if (!found || reader.next() || reader.error()) {
    return std::nullopt;
  }
  QList<QStringView> fields;
  fields.reserve(found->fields.size());
  for (const CsvField &field : found->fields) {
    fields.append(record.sliced(field.start, field.length));
  }
  return fields;
}

// For each record of the versions, a number that two records share if their
// texts are equal.
class RecordKeys {
public:
  QList<qsizetype> keysOf(const Version &version) {
    QList<qsizetype> keys;
    keys.reserve(version.records.size());
    for (qsizetype record = 0; record < version.records.size(); ++record) {
      const QStringView text = textOf(version, record);
      keys.append(
          m_numbers.tryEmplace(text, m_numbers.size()).iterator.value());
    }
    return keys;
  }

private:
  QHash<QStringView, qsizetype> m_numbers;
};

// A place in the ancestor and in a side.
struct Point {
  qsizetype ancestor = 0;
  qsizetype side = 0;
};

// A run of equal records of the ancestor and a side.
struct Block {
  Point start;
  qsizetype length = 0;
};

// The records [left, right) of the ancestor and [top, bottom) of a side.
struct Box {
  qsizetype left = 0;
  qsizetype top = 0;
  qsizetype right = 0;
  qsizetype bottom = 0;
};

// The furthest column of the paths on each diagonal of a box, from its top
// left and from its bottom right.
struct Search {
  qsizetype width = 0;
  qsizetype height = 0;
  // The width minus the height.
  qsizetype delta = 0;
  qsizetype offset = 0;
  QList<qsizetype> forward;
  QList<qsizetype> backward;
  // The diagonals at each end that left the box.
  qsizetype forwardStart = 0;
  qsizetype forwardEnd = 0;
  qsizetype backwardStart = 0;
  qsizetype backwardEnd = 0;
};

// The keys of the records of the ancestor and of a side.
struct KeyLists {
  QSpan<const qsizetype> ancestor;
  QSpan<const qsizetype> side;
};

// The diff of Myers in linear space, as diff_bisect of diff-match-patch has
// it, on the keys of the records.
class Diff {
public:
  explicit Diff(const KeyLists &keys) : m_keys(keys) {}

  // The runs of equal records in order. None for a difference of more than
  // maxDifference records.
  std::optional<QList<Block>> blocks() {
    QList<Box> boxes;
    boxes.append(Box{.left = 0,
                     .top = 0,
                     .right = m_keys.ancestor.size(),
                     .bottom = m_keys.side.size()});
    while (!boxes.isEmpty()) {
      if (!compare(boxes.takeLast(), boxes)) {
        return std::nullopt;
      }
    }
    std::ranges::sort(m_blocks, {},
                      [](const Block &block) { return block.start.ancestor; });
    return m_blocks;
  }

private:
  [[nodiscard]] bool same(Point point) const {
    return m_keys.ancestor[point.ancestor] == m_keys.side[point.side];
  }

  [[nodiscard]] qsizetype equalAfter(Point start, const Box &box) const {
    qsizetype length = 0;
    while (start.ancestor + length < box.right &&
           start.side + length < box.bottom &&
           same({.ancestor = start.ancestor + length,
                 .side = start.side + length})) {
      ++length;
    }
    return length;
  }

  [[nodiscard]] qsizetype equalBefore(Point end, const Box &box) const {
    qsizetype length = 0;
    while (end.ancestor - length > box.left && end.side - length > box.top &&
           same({.ancestor = end.ancestor - length - 1,
                 .side = end.side - length - 1})) {
      ++length;
    }
    return length;
  }

  void addBlock(Point start, qsizetype length) {
    if (length > 0) {
      m_blocks.append({.start = start, .length = length});
    }
  }

  // Adds the equal records at the ends of `box`, and the two boxes of the rest
  // to `boxes`.
  bool compare(Box box, QList<Box> &boxes) {
    const qsizetype prefix =
        equalAfter({.ancestor = box.left, .side = box.top}, box);
    addBlock({.ancestor = box.left, .side = box.top}, prefix);
    box.left += prefix;
    box.top += prefix;
    const qsizetype suffix =
        equalBefore({.ancestor = box.right, .side = box.bottom}, box);
    box.right -= suffix;
    box.bottom -= suffix;
    addBlock({.ancestor = box.right, .side = box.bottom}, suffix);
    if (box.left < box.right && box.top < box.bottom) {
      const std::optional<Point> split = middle(box);
      if (!split) {
        return false;
      }
      boxes.append(Box{.left = box.left,
                       .top = box.top,
                       .right = split->ancestor,
                       .bottom = split->side});
      boxes.append(Box{.left = split->ancestor,
                       .top = split->side,
                       .right = box.right,
                       .bottom = box.bottom});
    }
    return true;
  }

  // The end of the forward path where the two paths meet. The corner at the
  // top right when the box has no equal records, and none when the paths do
  // not meet in maxDifference records.
  [[nodiscard]] std::optional<Point> middle(const Box &box) const {
    const qsizetype width = box.right - box.left;
    const qsizetype height = box.bottom - box.top;
    const qsizetype maxSteps = (width + height + 1) / 2;
    const qsizetype steps = std::min(maxSteps, (maxDifference / 2) + 1);
    const qsizetype size = (2 * steps) + 4;
    Search search{.width = width,
                  .height = height,
                  .delta = width - height,
                  .offset = steps + 1,
                  .forward = QList<qsizetype>(size, -1),
                  .backward = QList<qsizetype>(size, -1)};
    search.forward[search.offset + 1] = 0;
    search.backward[search.offset + 1] = 0;
    for (qsizetype step = 0; step < steps; ++step) {
      if (const std::optional<Point> point = forwardStep(box, search, step)) {
        return point;
      }
      if (const std::optional<Point> point = backwardStep(box, search, step)) {
        return point;
      }
    }
    if (steps < maxSteps) {
      return std::nullopt;
    }
    return Point{.ancestor = box.right, .side = box.top};
  }

  std::optional<Point> forwardStep(const Box &box, Search &search,
                                   qsizetype step) const {
    QList<qsizetype> &furthest = search.forward;
    for (qsizetype diagonal = search.forwardStart - step;
         diagonal <= step - search.forwardEnd; diagonal += 2) {
      const qsizetype index = search.offset + diagonal;
      const bool down =
          diagonal == -step ||
          (diagonal != step && furthest.at(index - 1) < furthest.at(index + 1));
      qsizetype column =
          down ? furthest.at(index + 1) : furthest.at(index - 1) + 1;
      column += equalAfter(
          {.ancestor = box.left + column, .side = box.top + column - diagonal},
          box);
      furthest[index] = column;
      if (column > search.width) {
        search.forwardEnd += 2;
      } else if (column - diagonal > search.height) {
        search.forwardStart += 2;
      } else if (search.delta % 2 != 0) {
        const qsizetype mirror = search.offset + search.delta - diagonal;
        if (mirror >= 0 && mirror < search.backward.size() &&
            search.backward.at(mirror) != -1 &&
            column >= search.width - search.backward.at(mirror)) {
          return Point{.ancestor = box.left + column,
                       .side = box.top + column - diagonal};
        }
      }
    }
    return std::nullopt;
  }

  std::optional<Point> backwardStep(const Box &box, Search &search,
                                    qsizetype step) const {
    QList<qsizetype> &furthest = search.backward;
    for (qsizetype diagonal = search.backwardStart - step;
         diagonal <= step - search.backwardEnd; diagonal += 2) {
      const qsizetype index = search.offset + diagonal;
      const bool down =
          diagonal == -step ||
          (diagonal != step && furthest.at(index - 1) < furthest.at(index + 1));
      qsizetype column =
          down ? furthest.at(index + 1) : furthest.at(index - 1) + 1;
      column += equalBefore({.ancestor = box.right - column,
                             .side = box.bottom - column + diagonal},
                            box);
      furthest[index] = column;
      if (column > search.width) {
        search.backwardEnd += 2;
      } else if (column - diagonal > search.height) {
        search.backwardStart += 2;
      } else if (search.delta % 2 == 0) {
        const qsizetype mirror = search.offset + search.delta - diagonal;
        if (mirror >= 0 && mirror < search.forward.size() &&
            search.forward.at(mirror) != -1 &&
            search.forward.at(mirror) >= search.width - column) {
          const qsizetype forwardColumn = search.forward.at(mirror);
          return Point{.ancestor = box.left + forwardColumn,
                       .side =
                           box.top + forwardColumn - (mirror - search.offset)};
        }
      }
    }
    return std::nullopt;
  }

  KeyLists m_keys;
  QList<Block> m_blocks;
};

// A run [first, end) of the ancestor that a side replaced with its records
// [sideFirst, sideEnd).
struct Change {
  qsizetype first = 0;
  qsizetype end = 0;
  qsizetype sideFirst = 0;
  qsizetype sideEnd = 0;
};

bool onlyAdds(const Change &change) { return change.first == change.end; }

bool onlyRemoves(const Change &change) {
  return change.sideFirst == change.sideEnd;
}

// True if each change puts in as many records as it removes, so that each
// record of the side stands for the record of the ancestor at its place.
bool replacesOneForOne(const QList<Change> &changes) {
  return std::ranges::all_of(changes, [](const Change &change) {
    return change.sideEnd - change.sideFirst == change.end - change.first;
  });
}

QList<Change> changesOf(const QList<Block> &blocks, Point end) {
  QList<Change> changes;
  Point next;
  const auto close = [&changes, &next](Point start) {
    if (start.ancestor > next.ancestor || start.side > next.side) {
      changes.append({.first = next.ancestor,
                      .end = start.ancestor,
                      .sideFirst = next.side,
                      .sideEnd = start.side});
    }
  };
  for (const Block &block : blocks) {
    close(block.start);
    next = {.ancestor = block.start.ancestor + block.length,
            .side = block.start.side + block.length};
  }
  close(end);
  return changes;
}

// Rule 4.
bool overlap(const Change &one, const Change &other) {
  if (std::max(one.first, other.first) < std::min(one.end, other.end)) {
    return true;
  }
  const auto addsInside = [](const Change &adding, const Change &run) {
    return onlyAdds(adding) && run.first < adding.first &&
           adding.first < run.end;
  };
  return addsInside(one, other) || addsInside(other, one) ||
         (onlyAdds(one) && onlyAdds(other) && one.first == other.first);
}

// A change of ours and a change of theirs that overlap.
struct Edge {
  qsizetype ours = 0;
  qsizetype theirs = 0;
};

class DisjointSets {
public:
  explicit DisjointSets(qsizetype size) : m_parents(size) {
    std::ranges::copy(std::views::iota(qsizetype{0}, size), m_parents.begin());
  }

  qsizetype root(qsizetype node) {
    while (m_parents.at(node) != node) {
      m_parents[node] = m_parents.at(m_parents.at(node));
      node = m_parents.at(node);
    }
    return node;
  }

  void join(Edge edge) { m_parents[root(edge.ours)] = root(edge.theirs); }

private:
  QList<qsizetype> m_parents;
};

// Changes that overlap, also through other ones, and the run of the ancestor
// that they cover.
struct Part {
  qsizetype first = 0;
  qsizetype end = 0;
  QList<Change> ours;
  QList<Change> theirs;
};

void addChange(Part &part, const Change &change, bool isOurs) {
  const bool empty = part.ours.isEmpty() && part.theirs.isEmpty();
  part.first = empty ? change.first : std::min(part.first, change.first);
  part.end = empty ? change.end : std::max(part.end, change.end);
  (isOurs ? part.ours : part.theirs).append(change);
}

bool onlyAdds(const Part &part) {
  const auto adds = [](const Change &change) { return onlyAdds(change); };
  return std::ranges::all_of(part.ours, adds) &&
         std::ranges::all_of(part.theirs, adds);
}

// The records of both sides in the run of a part.
struct PartRecords {
  QList<Piece> ours;
  QList<Piece> theirs;
};

bool sameTexts(const PartRecords &records) {
  return std::ranges::equal(records.ours, records.theirs, {}, &Piece::text,
                            &Piece::text);
}

// Rule 6 for parts that only add: the local records, then the remote ones
// that are not among them, each one as often as it is more often there.
QList<Piece> addedRecords(const PartRecords &records) {
  QHash<QStringView, qsizetype> local;
  for (const Piece &piece : records.ours) {
    ++local[piece.text];
  }
  QList<Piece> pieces;
  pieces.reserve(records.ours.size() + records.theirs.size());
  pieces.append(records.ours);
  for (const Piece &piece : records.theirs) {
    const auto found = local.find(piece.text);
    if (found != local.end() && found.value() > 0) {
      --found.value();
    } else {
      pieces.append(piece);
    }
  }
  return pieces;
}

// The texts of one record in the three versions.
struct RecordTexts {
  QStringView ancestor;
  QStringView ours;
  QStringView theirs;
};

// Rule 6 for a record that both sides changed: the change of each side in
// each field.
std::optional<QString> mergedFields(const RecordTexts &texts,
                                    const CsvFormat &format) {
  const auto ancestor = fieldsOf(texts.ancestor, format);
  const auto ours = fieldsOf(texts.ours, format);
  const auto theirs = fieldsOf(texts.theirs, format);
  if (!ancestor || !ours || !theirs || ours->size() != ancestor->size() ||
      theirs->size() != ancestor->size()) {
    return std::nullopt;
  }
  QStringList fields;
  for (qsizetype field = 0; field < ancestor->size(); ++field) {
    const QStringView mine = ours->at(field);
    const QStringView other = theirs->at(field);
    if (other == ancestor->at(field) || other == mine) {
      fields.append(mine.toString());
    } else if (mine == ancestor->at(field)) {
      fields.append(other.toString());
    } else {
      return std::nullopt;
    }
  }
  return fields.join(separatorCharacter(format.separator));
}

// Rule 6 of "Editing and writing".
QStringView lineEndFor(const QList<Piece> &pieces, qsizetype index) {
  for (qsizetype before = index - 1; before >= 0; --before) {
    if (!pieces.at(before).lineEnd.isEmpty()) {
      return pieces.at(before).lineEnd;
    }
  }
  for (qsizetype after = index + 1; after < pieces.size(); ++after) {
    if (!pieces.at(after).lineEnd.isEmpty()) {
      return pieces.at(after).lineEnd;
    }
  }
  return u"\n";
}

// Rule 7. An empty last record keeps a line end, and an empty record after a
// CR does not end with a LF alone: else the reader would not see it.
void placeLineEnds(QList<Piece> &pieces, bool lastHasLineEnd) {
  const qsizetype last = pieces.size() - 1;
  for (qsizetype index = 0; index < last; ++index) {
    if (pieces.at(index).lineEnd.isEmpty()) {
      pieces[index].lineEnd = lineEndFor(pieces, index);
    }
  }
  if (last < 0) {
    return;
  }
  if (!lastHasLineEnd && (!pieces.at(last).text.isEmpty() || last == 0)) {
    pieces[last].lineEnd = {};
  } else if (pieces.at(last).lineEnd.isEmpty()) {
    pieces[last].lineEnd = lineEndFor(pieces, last);
  }
  for (qsizetype index = 1; index <= last; ++index) {
    if (pieces.at(index).text.isEmpty() && pieces.at(index).lineEnd == u"\n" &&
        pieces.at(index - 1).lineEnd == u"\r") {
      pieces[index].lineEnd = u"\r\n";
    }
  }
}

QString joined(const QList<Piece> &pieces) {
  qsizetype size = 0;
  for (const Piece &piece : pieces) {
    size += piece.text.size() + piece.lineEnd.size();
  }
  QString text;
  text.reserve(size);
  for (const Piece &piece : pieces) {
    text.append(piece.text);
    text.append(piece.lineEnd);
  }
  return text;
}

// True if `text` reads as the records of `pieces`.
bool readsBack(const QString &text, const QList<Piece> &pieces,
               const CsvFormat &format) {
  CsvReader reader(text, format.separator, format.quotes);
  qsizetype index = 0;
  while (const std::optional<CsvRecord> record = reader.next()) {
    if (index == pieces.size() ||
        QStringView(text).sliced(record->start, record->length) !=
            pieces.at(index).text) {
      return false;
    }
    ++index;
  }
  return !reader.error() && index == pieces.size();
}

// A side of the merge, with its changes from the ancestor.
struct Side {
  const Version *version = nullptr;
  QList<qsizetype> keys;
  QList<Change> changes;
  // For each record of the ancestor, its index in the side, or -1 if a
  // change of the side replaced it.
  QList<qsizetype> kept;
};

// The records [first, end) of a version, or of the ancestor.
struct Run {
  qsizetype first = 0;
  qsizetype end = 0;
};

class Merge {
public:
  Merge(const Version &ancestor, const Version &ours, const Version &theirs)
      : m_ancestor(&ancestor) {
    RecordKeys keys;
    m_ancestorKeys = keys.keysOf(ancestor);
    m_ours = {
        .version = &ours, .keys = keys.keysOf(ours), .changes = {}, .kept = {}};
    m_theirs = {.version = &theirs,
                .keys = keys.keysOf(theirs),
                .changes = {},
                .kept = {}};
    for (const Record &record : ancestor.records) {
      m_fieldCounts.insert(record.fieldCount);
    }
  }

  std::optional<QByteArray> result() {
    if (!findChanges(m_ours) || !findChanges(m_theirs)) {
      return std::nullopt;
    }
    if ((!m_theirs.changes.isEmpty() && changesTheShape(m_ours)) ||
        (!m_ours.changes.isEmpty() && changesTheShape(m_theirs))) {
      return std::nullopt;
    }
    std::optional<QList<Piece>> pieces = mergedPieces();
    if (!pieces) {
      return std::nullopt;
    }
    const Version &local = *m_ours.version;
    placeLineEnds(*pieces, !local.records.isEmpty() &&
                               local.records.last().lineEndLength > 0);
    const QString text = joined(*pieces);
    if (!readsBack(text, *pieces, local.format)) {
      return std::nullopt;
    }
    auto bytes = encodeCsv(text, local.format.encoding, local.byteOrderMark);
    if (!bytes) {
      return std::nullopt;
    }
    return *std::move(bytes);
  }

private:
  // Rule 2.
  bool findChanges(Side &side) const {
    const std::optional<QList<Block>> blocks =
        Diff({.ancestor = m_ancestorKeys, .side = side.keys}).blocks();
    if (!blocks) {
      return false;
    }
    side.changes = changesOf(
        *blocks, {.ancestor = m_ancestorKeys.size(), .side = side.keys.size()});
    moveToFirstPlace(side);
    side.kept = QList<qsizetype>(m_ancestorKeys.size(), -1);
    qsizetype ancestor = 0;
    qsizetype offset = 0;
    for (const Change &change : std::as_const(side.changes)) {
      for (; ancestor < change.first; ++ancestor) {
        side.kept[ancestor] = ancestor + offset;
      }
      ancestor = change.end;
      offset +=
          (change.sideEnd - change.sideFirst) - (change.end - change.first);
    }
    for (; ancestor < m_ancestorKeys.size(); ++ancestor) {
      side.kept[ancestor] = ancestor + offset;
    }
    return true;
  }

  // "If several changes at one place give the same difference, always take
  // the first place": a change that only adds or only removes records moves
  // up past the equal records before it, and joins a change that it reaches.
  void moveToFirstPlace(Side &side) const {
    QList<Change> moved;
    moved.reserve(side.changes.size());
    for (Change change : std::as_const(side.changes)) {
      const qsizetype floor = moved.isEmpty() ? 0 : moved.last().end;
      while (change.first > floor && canMoveUp(change, side)) {
        --change.first;
        --change.end;
        --change.sideFirst;
        --change.sideEnd;
      }
      if (!moved.isEmpty() && moved.last().end == change.first) {
        moved.last().end = change.end;
        moved.last().sideEnd = change.sideEnd;
      } else {
        moved.append(change);
      }
    }
    side.changes = moved;
  }

  [[nodiscard]] bool canMoveUp(const Change &change, const Side &side) const {
    if (onlyAdds(change)) {
      return side.keys.at(change.sideFirst - 1) ==
             side.keys.at(change.sideEnd - 1);
    }
    return onlyRemoves(change) && m_ancestorKeys.at(change.first - 1) ==
                                      m_ancestorKeys.at(change.end - 1);
  }

  // Rule 3.
  [[nodiscard]] bool changesTheShape(const Side &side) const {
    return changesTheFirstRecord(side) || hasNewFieldCount(side) ||
           movesARecord(side);
  }

  [[nodiscard]] bool changesTheFirstRecord(const Side &side) const {
    const Version &version = *side.version;
    if (version.records.isEmpty() || m_ancestor->records.isEmpty()) {
      return version.records.size() != m_ancestor->records.size();
    }
    if (side.keys.first() == m_ancestorKeys.first()) {
      return false;
    }
    const auto fields = fieldsOf(textOf(version, 0), version.format);
    const auto before = fieldsOf(textOf(*m_ancestor, 0), m_ancestor->format);
    if (!fields || !before || fields->size() != before->size()) {
      return true;
    }
    qsizetype others = 0;
    for (qsizetype field = 0; field < fields->size(); ++field) {
      if (csvValue(fields->at(field), version.format.quotes) !=
          csvValue(before->at(field), version.format.quotes)) {
        ++others;
      }
    }
    return others >= 2;
  }

  [[nodiscard]] bool hasNewFieldCount(const Side &side) const {
    for (const Change &change : side.changes) {
      for (qsizetype record = change.sideFirst; record < change.sideEnd;
           ++record) {
        if (!m_fieldCounts.contains(
                side.version->records.at(record).fieldCount)) {
          return true;
        }
      }
    }
    return false;
  }

  [[nodiscard]] bool movesARecord(const Side &side) const {
    QSet<qsizetype> removed;
    QSet<qsizetype> added;
    for (const Change &change : side.changes) {
      for (qsizetype record = change.first; record < change.end; ++record) {
        removed.insert(m_ancestorKeys.at(record));
      }
      for (qsizetype record = change.sideFirst; record < change.sideEnd;
           ++record) {
        added.insert(side.keys.at(record));
      }
    }
    return removed.intersects(added);
  }

  // Rule 4, in the order of the ancestor.
  [[nodiscard]] QList<Part> parts() const {
    const QList<Change> &ours = m_ours.changes;
    const QList<Change> &theirs = m_theirs.changes;
    DisjointSets sets(ours.size() + theirs.size());
    qsizetype next = 0;
    for (qsizetype mine = 0; mine < ours.size(); ++mine) {
      const Change &change = ours.at(mine);
      while (next < theirs.size() && theirs.at(next).end < change.first) {
        ++next;
      }
      for (qsizetype other = next;
           other < theirs.size() && theirs.at(other).first <= change.end;
           ++other) {
        if (overlap(change, theirs.at(other))) {
          sets.join({.ours = mine, .theirs = ours.size() + other});
        }
      }
    }
    QHash<qsizetype, qsizetype> partOfRoot;
    QList<Part> parts;
    parts.reserve(ours.size() + theirs.size());
    for (qsizetype node = 0; node < ours.size() + theirs.size(); ++node) {
      const qsizetype root = sets.root(node);
      if (!partOfRoot.contains(root)) {
        partOfRoot.insert(root, parts.size());
        parts.append(Part{});
      }
      const bool isOurs = node < ours.size();
      addChange(parts[partOfRoot.value(root)],
                isOurs ? ours.at(node) : theirs.at(node - ours.size()), isOurs);
    }
    std::ranges::sort(parts, {}, [](const Part &part) {
      return std::pair(part.first, part.end);
    });
    return parts;
  }

  // The records of the merged file, before rule 7.
  std::optional<QList<Piece>> mergedPieces() {
    QList<Piece> pieces;
    pieces.reserve(m_ours.version->records.size() +
                   m_theirs.version->records.size());
    qsizetype position = 0;
    const QList<Part> allParts = parts();
    for (const Part &part : allParts) {
      const std::optional<QList<Piece>> records = recordsOf(part);
      if (!records ||
          !appendKept(m_ours, pieces, {.first = position, .end = part.first})) {
        return std::nullopt;
      }
      pieces.append(*records);
      position = std::max(position, part.end);
    }
    if (!appendKept(m_ours, pieces,
                    {.first = position, .end = m_ancestorKeys.size()})) {
      return std::nullopt;
    }
    return pieces;
  }

  // Rules 5 and 6.
  std::optional<QList<Piece>> recordsOf(const Part &part) {
    if (part.theirs.isEmpty()) {
      return piecesOf(m_ours, part.ours, part);
    }
    if (part.ours.isEmpty()) {
      return piecesOf(m_theirs, part.theirs, part);
    }
    return resolved(part);
  }

  // The records of `side` that stand for the records `run` of the ancestor.
  static bool appendKept(const Side &side, QList<Piece> &pieces, Run run) {
    for (qsizetype record = run.first; record < run.end; ++record) {
      const qsizetype kept = side.kept.at(record);
      if (kept < 0) {
        return false;
      }
      pieces.append(pieceOf(*side.version, kept));
    }
    return true;
  }

  // The records of `side` in the run of `part`, with `changes`, its changes
  // there.
  static std::optional<QList<Piece>>
  piecesOf(const Side &side, const QList<Change> &changes, const Part &part) {
    QList<Piece> pieces;
    qsizetype position = part.first;
    for (const Change &change : changes) {
      if (!appendKept(side, pieces, {.first = position, .end = change.first})) {
        return std::nullopt;
      }
      for (qsizetype record = change.sideFirst; record < change.sideEnd;
           ++record) {
        pieces.append(pieceOf(*side.version, record));
      }
      position = std::max(position, change.end);
    }
    if (!appendKept(side, pieces, {.first = position, .end = part.end})) {
      return std::nullopt;
    }
    return pieces;
  }

  // Rule 6.
  std::optional<QList<Piece>> resolved(const Part &part) {
    const auto ours = piecesOf(m_ours, part.ours, part);
    const auto theirs = piecesOf(m_theirs, part.theirs, part);
    if (!ours || !theirs) {
      return std::nullopt;
    }
    const PartRecords records{.ours = *ours, .theirs = *theirs};
    if (sameTexts(records)) {
      return records.ours;
    }
    if (onlyAdds(part)) {
      return addedRecords(records);
    }
    if (replacesOneForOne(part.ours) && replacesOneForOne(part.theirs)) {
      return byRecord(part, records);
    }
    return std::nullopt;
  }

  std::optional<QList<Piece>> byRecord(const Part &part,
                                       const PartRecords &records) {
    QList<Piece> pieces;
    pieces.reserve(records.ours.size());
    for (qsizetype index = 0; index < records.ours.size(); ++index) {
      const QStringView ancestor = textOf(*m_ancestor, part.first + index);
      const Piece &mine = records.ours.at(index);
      const Piece &other = records.theirs.at(index);
      if (other.text == ancestor || other.text == mine.text) {
        pieces.append(mine);
        continue;
      }
      if (mine.text == ancestor) {
        pieces.append(other);
        continue;
      }
      std::optional<QString> fields = mergedFields(
          {.ancestor = ancestor, .ours = mine.text, .theirs = other.text},
          m_ancestor->format);
      if (!fields) {
        return std::nullopt;
      }
      m_joined.append(*std::move(fields));
      pieces.append({.text = m_joined.constLast(), .lineEnd = mine.lineEnd});
    }
    return pieces;
  }

  const Version *m_ancestor;
  QList<qsizetype> m_ancestorKeys;
  QSet<qsizetype> m_fieldCounts;
  Side m_ours;
  Side m_theirs;
  // The texts of the records that both sides changed in other fields.
  QStringList m_joined;
};

} // namespace

std::optional<QByteArray> mergeCsvFiles(const FileVersions &versions) {
  if (versions.ours == versions.theirs ||
      versions.ancestor == versions.theirs) {
    return versions.ours;
  }
  if (!versions.ancestor) {
    return std::nullopt;
  }
  if (*versions.ancestor == versions.ours) {
    return versions.theirs;
  }
  if (std::ranges::any_of(
          std::array{versions.ancestor->size(), versions.ours.size(),
                     versions.theirs.size()},
          [](qsizetype size) { return size > largestMergedFile; })) {
    return std::nullopt;
  }
  const std::optional<Version> ancestor = readVersion(*versions.ancestor);
  const std::optional<Version> ours = readVersion(versions.ours);
  const std::optional<Version> theirs = readVersion(versions.theirs);
  if (!ancestor || !ours || !theirs || !sameShape(*ancestor, *ours) ||
      !sameShape(*ancestor, *theirs)) {
    return std::nullopt;
  }
  return Merge(*ancestor, *ours, *theirs).result();
}
