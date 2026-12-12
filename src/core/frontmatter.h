#pragma once

#include <QCoreApplication>
#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <expected>
#include <optional>

// The value of one key of a frontmatter block.
struct FrontmatterValue {
  enum class Kind {
    // `key: value`, without the quotes of a quoted value.
    Scalar,
    // `key: [a, b]`, or `key:` with `- item` lines below it.
    List,
    // A value with a deeper structure, as written.
    Raw,
  };

  Kind kind = Kind::Scalar;
  // A scalar and a raw value have one text, and a list has one for each item.
  QStringList texts;
};

struct FrontmatterEntry {
  QString key;
  FrontmatterValue value;
  // The 0-based lines of the key and of its value.
  int firstLine = 0;
  int lastLine = 0;
};

// A key, and the value of its new line.
struct FrontmatterChange {
  QString key;
  // A scalar, as the line holds it.
  QString value;
};

// FM-01: the flat map between two lines of `---` at the start of a note.
class Frontmatter {
  Q_DECLARE_TR_FUNCTIONS(Frontmatter)

public:
  // FM-02 and FM-03. A block with no closing line is no block, and its error
  // is on line 0. A block with a line that is not a key ends at its closing
  // line, as a good block does.
  static Frontmatter parse(QStringView text);
  // A line of `---`, which opens and closes the block.
  static bool isFence(QStringView line);

  // The lines of the block with its two `---` lines: the body starts at this
  // line. 0 for a text with no block.
  [[nodiscard]] int lineCount() const;
  // FM-03: the 0-based line of the first error of the block.
  [[nodiscard]] std::optional<int> errorLine() const;
  [[nodiscard]] const QList<FrontmatterEntry> &entries() const;
  // The value of the first entry of `key`.
  [[nodiscard]] std::optional<FrontmatterValue> value(QStringView key) const;

  // `text` with the line `key: value` in place of the lines of the key, or as
  // the last line of the block, or in a new block for a text with none. Each
  // other line stays. Refuses a block with no closing line.
  static std::expected<QString, QString>
  withValue(QStringView text, const FrontmatterChange &change);

private:
  int m_lineCount = 0;
  std::optional<int> m_errorLine = std::nullopt;
  QList<FrontmatterEntry> m_entries;
};
