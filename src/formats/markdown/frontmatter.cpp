#include "frontmatter.h"

#include <QStringTokenizer>

#include <algorithm>
#include <vector>

using namespace Qt::StringLiterals;

namespace {

constexpr QStringView fence = u"---";

QStringView unquoted(QStringView text) {
  const bool quoted = text.size() >= 2 && text.front() == text.back() &&
                      (text.front() == u'"' || text.front() == u'\'');
  return quoted ? text.sliced(1, text.size() - 2) : text;
}

bool isListItem(QStringView line) {
  const QStringView item = line.trimmed();
  return item == u"-" || item.startsWith(u"- ");
}

// A line of the block that holds no key: an item or a deeper level of the key
// above it.
bool isBelowAKey(QStringView line) {
  return line.front().isSpace() || isListItem(line);
}

// The colon after the key of `line`: the first one before a space or the end of
// the line.
qsizetype separatorOf(QStringView line) {
  for (qsizetype colon = line.indexOf(u':'); colon >= 0;
       colon = line.indexOf(u':', colon + 1)) {
    if (colon + 1 == line.size() || line.at(colon + 1).isSpace()) {
      return colon;
    }
  }
  return -1;
}

// The items of a flow list such as `a, "b, c"`. A comma inside quotes stays
// in its item (TAG-03).
QStringList flowItemsOf(QStringView list) {
  QStringList items;
  items.reserve(list.count(u',') + 1);
  QChar quote;
  qsizetype start = 0;
  for (qsizetype index = 0; index <= list.size(); ++index) {
    const QChar character = index < list.size() ? list.at(index) : QChar(u',');
    if (!quote.isNull()) {
      quote = character == quote ? QChar() : quote;
    } else if (character == u'"' || character == u'\'') {
      quote = character;
    } else if (character == u',') {
      if (const QStringView item =
              unquoted(list.sliced(start, index - start).trimmed());
          !item.isEmpty()) {
        items.append(item.toString());
      }
      start = index + 1;
    }
  }
  return items;
}

FrontmatterValue valueOnTheKeyLine(QStringView value) {
  if (value.startsWith(u'[') && value.endsWith(u']')) {
    return {.kind = FrontmatterValue::Kind::List,
            .texts = flowItemsOf(value.sliced(1, value.size() - 2))};
  }
  if (value.startsWith(u'{') || value.startsWith(u'|') ||
      value.startsWith(u'>')) {
    return {.kind = FrontmatterValue::Kind::Raw, .texts = {value.toString()}};
  }
  return {.kind = FrontmatterValue::Kind::Scalar,
          .texts = {unquoted(value).toString()}};
}

// A key line, and the lines below it.
struct PendingEntry {
  QString key;
  QStringView value;
  QList<QStringView> below;
  int firstLine = 0;
  int lastLine = 0;
};

FrontmatterValue valueOf(const PendingEntry &entry) {
  if (entry.below.isEmpty()) {
    return valueOnTheKeyLine(entry.value);
  }
  if (entry.value.isEmpty() &&
      std::ranges::all_of(entry.below, [](QStringView line) {
        return line.trimmed().isEmpty() || isListItem(line);
      })) {
    QStringList items;
    items.reserve(entry.below.size());
    for (const QStringView line : entry.below) {
      if (isListItem(line)) {
        items.append(unquoted(line.trimmed().sliced(1).trimmed()).toString());
      }
    }
    return {.kind = FrontmatterValue::Kind::List, .texts = items};
  }
  QStringList lines;
  lines.reserve(entry.below.size() + 1);
  if (!entry.value.isEmpty()) {
    lines.append(entry.value.toString());
  }
  for (const QStringView line : entry.below) {
    lines.append(line.toString());
  }
  return {.kind = FrontmatterValue::Kind::Raw, .texts = {lines.join(u'\n')}};
}

// Reads the lines between the two fences, one at a time.
class EntryReader {
public:
  void read(QStringView line, int number) {
    if (line.trimmed().isEmpty() || line.trimmed().startsWith(u'#')) {
      return;
    }
    if (isBelowAKey(line)) {
      if (m_pending.empty()) {
        markError(number);
        return;
      }
      PendingEntry &entry = m_pending.back();
      entry.below.append(line);
      entry.lastLine = number;
      return;
    }
    const qsizetype colon = separatorOf(line);
    if (colon <= 0) {
      markError(number);
      return;
    }
    m_pending.push_back({.key = line.first(colon).trimmed().toString(),
                         .value = line.sliced(colon + 1).trimmed(),
                         .below = {},
                         .firstLine = number,
                         .lastLine = number});
  }

  [[nodiscard]] QList<FrontmatterEntry> entries() const {
    QList<FrontmatterEntry> entries;
    entries.reserve(static_cast<qsizetype>(m_pending.size()));
    for (const PendingEntry &entry : m_pending) {
      entries.append({.key = entry.key,
                      .value = valueOf(entry),
                      .firstLine = entry.firstLine,
                      .lastLine = entry.lastLine});
    }
    return entries;
  }

  [[nodiscard]] std::optional<int> errorLine() const { return m_errorLine; }

private:
  void markError(int number) {
    if (!m_errorLine) {
      m_errorLine = number;
    }
  }

  std::vector<PendingEntry> m_pending;
  std::optional<int> m_errorLine = std::nullopt;
};

} // namespace

bool Frontmatter::isFence(QStringView line) {
  return line.startsWith(fence) &&
         line.sliced(fence.size()).trimmed().isEmpty();
}

Frontmatter Frontmatter::parse(QStringView text) {
  Frontmatter frontmatter;
  EntryReader reader;
  int number = 0;
  for (const QStringView line : qTokenize(text, u'\n')) {
    if (number == 0 && !isFence(line)) {
      return frontmatter;
    }
    if (number > 0 && isFence(line)) {
      frontmatter.m_lineCount = number + 1;
      frontmatter.m_errorLine = reader.errorLine();
      frontmatter.m_entries = reader.entries();
      return frontmatter;
    }
    if (number > 0) {
      reader.read(line, number);
    }
    ++number;
  }
  frontmatter.m_errorLine = 0;
  return frontmatter;
}

int Frontmatter::lineCount() const { return m_lineCount; }

std::optional<int> Frontmatter::errorLine() const { return m_errorLine; }

const QList<FrontmatterEntry> &Frontmatter::entries() const {
  return m_entries;
}

std::optional<FrontmatterValue> Frontmatter::value(QStringView key) const {
  const auto entry = std::ranges::find(m_entries, key, &FrontmatterEntry::key);
  if (entry == m_entries.end()) {
    return std::nullopt;
  }
  return entry->value;
}

std::expected<QString, QString>
Frontmatter::withValue(QStringView text, const FrontmatterChange &change) {
  const Frontmatter frontmatter = parse(text);
  const QString line = change.key + u": "_s + change.value;
  if (frontmatter.m_lineCount == 0) {
    if (frontmatter.m_errorLine) {
      return std::unexpected(
          tr("The frontmatter has no closing line, so %1 cannot change")
              .arg(change.key));
    }
    return u"---\n"_s + line + u"\n---\n"_s + text;
  }
  QStringList lines = text.toString().split(u'\n');
  const auto entry = std::ranges::find(frontmatter.m_entries, change.key,
                                       &FrontmatterEntry::key);
  if (entry == frontmatter.m_entries.end()) {
    lines.insert(frontmatter.m_lineCount - 1, line);
  } else {
    lines.replace(entry->firstLine, line);
    lines.remove(entry->firstLine + 1, entry->lastLine - entry->firstLine);
  }
  return lines.join(u'\n');
}
