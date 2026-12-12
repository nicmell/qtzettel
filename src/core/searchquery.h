#pragma once

#include <QCoreApplication>
#include <QList>
#include <QString>
#include <QStringView>

#include <expected>

struct SearchTerm {
  enum class Kind {
    // SRCH-03: a word of the text, or one of its close variants.
    Word,
    // `term*`: a word that starts with the text.
    Prefix,
    // `#tag`: the tag, or a tag below it.
    Tag,
    // `@name`
    Author,
    // A value of a key of the frontmatter. The text of a query has no form
    // for it.
    Attribute,
  };

  Kind kind = Kind::Word;
  // Word and Prefix: the text in Unicode form C. Tag and Author: the key from
  // comparisonKey(). Attribute: the value as the note writes it.
  QString text;
  // Attribute: the key of the frontmatter.
  QString key;
};

// The terms of one condition of a search. A note meets the condition when it
// has one of the terms, or none of them for an excluded condition.
struct SearchClause {
  QList<SearchTerm> terms;
  bool excluded = false;
};

// The text that the user typed for a search, as conditions that a note meets
// all of: `alpha beta`, `alpha OR beta`, `alpha -beta`, `alph*`, `#tag` and
// `@name`.
class SearchQuery {
  Q_DECLARE_TR_FUNCTIONS(SearchQuery)

public:
  // SRCH-05: each term of `filters` is one more condition, before the ones of
  // the text. Refuses an excluded term with no other term before it, and a
  // query with no term.
  static std::expected<SearchQuery, QString>
  parse(QStringView text, const QList<SearchTerm> &filters = {});

  [[nodiscard]] const QList<SearchClause> &clauses() const;

private:
  explicit SearchQuery(QList<SearchClause> clauses);

  QList<SearchClause> m_clauses;
};
