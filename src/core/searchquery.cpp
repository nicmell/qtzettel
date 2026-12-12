#include "searchquery.h"

#include "textkey.h"

#include <QChar>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// A word of the query, and whether an OR joins it to the word before it.
struct QueryWord {
  QString text;
  bool joined = false;
};

bool isOperator(const QStringList &words, qsizetype index) {
  const auto isTerm = [&words](qsizetype other) {
    return other >= 0 && other < words.size() && words.at(other) != u"OR" &&
           !words.at(other).startsWith(u'-');
  };
  return words.at(index) == u"OR" && isTerm(index - 1) && isTerm(index + 1);
}

// The words of `text`. An OR between two terms joins them, and each other OR
// is a word.
QList<QueryWord> wordsOf(QStringView text) {
  static const QRegularExpression spaces(uR"(\s+)"_s);
  const QStringList words = text.toString()
                                .normalized(QString::NormalizationForm_C)
                                .split(spaces, Qt::SkipEmptyParts);
  QList<QueryWord> queryWords;
  queryWords.reserve(words.size());
  bool joined = false;
  for (qsizetype index = 0; index < words.size(); ++index) {
    if (isOperator(words, index)) {
      joined = true;
      continue;
    }
    queryWords.append({.text = words.at(index), .joined = joined});
    joined = false;
  }
  return queryWords;
}

bool hasLetterOrNumber(QStringView text) {
  return std::ranges::any_of(text.toUcs4(), [](char32_t character) {
    return QChar::isLetterOrNumber(character);
  });
}

// The term of a word, or none for a word with nothing to search for.
std::optional<SearchTerm> termOf(QStringView word) {
  if (word.size() > 1 && word.startsWith(u'#')) {
    return SearchTerm{.kind = SearchTerm::Kind::Tag,
                      .text = comparisonKey(word.sliced(1))};
  }
  if (word.size() > 1 && word.startsWith(u'@')) {
    return SearchTerm{.kind = SearchTerm::Kind::Author,
                      .text = comparisonKey(word.sliced(1))};
  }
  const bool prefix = word.size() > 1 && word.endsWith(u'*');
  const QStringView text = prefix ? word.chopped(1) : word;
  if (!hasLetterOrNumber(text)) {
    return std::nullopt;
  }
  return SearchTerm{.kind = prefix ? SearchTerm::Kind::Prefix
                                   : SearchTerm::Kind::Word,
                    .text = text.toString()};
}

bool hasIncludedClause(const QList<SearchClause> &clauses) {
  return std::ranges::any_of(
      clauses, [](const SearchClause &clause) { return !clause.excluded; });
}

} // namespace

std::expected<SearchQuery, QString> SearchQuery::parse(QStringView text) {
  QList<SearchClause> clauses;
  const QList<QueryWord> words = wordsOf(text);
  for (const QueryWord &word : words) {
    const bool excluded = word.text.size() > 1 && word.text.startsWith(u'-');
    const std::optional<SearchTerm> term =
        termOf(excluded ? QStringView(word.text).sliced(1) : word.text);
    if (!term) {
      continue;
    }
    if (excluded && !hasIncludedClause(clauses)) {
      return std::unexpected(
          tr("The excluded term %1 needs another term before it")
              .arg(word.text));
    }
    if (word.joined && !clauses.isEmpty()) {
      clauses.last().terms.append(*term);
    } else {
      clauses.append({.terms = {*term}, .excluded = excluded});
    }
  }
  if (!hasIncludedClause(clauses)) {
    return std::unexpected(tr("The search has no term to look for"));
  }
  return SearchQuery(std::move(clauses));
}

SearchQuery::SearchQuery(QList<SearchClause> clauses)
    : m_clauses(std::move(clauses)) {}

const QList<SearchClause> &SearchQuery::clauses() const { return m_clauses; }
