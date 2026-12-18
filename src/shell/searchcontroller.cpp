#include "searchcontroller.h"

#include "documentformat.h"
#include "fileoperations.h"
#include "searchquery.h"
#include "textkey.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

bool hasTag(const QStringList &tags, const QString &tag) {
  const QString key = comparisonKey(tag);
  return std::ranges::any_of(tags, [&key](const QString &other) {
    return comparisonKey(other) == key;
  });
}

// pdfFormatId of pdfformat.h: the view of the format finds the term of the
// fragment `search=<term>`.
constexpr QStringView pdfFormatId = u"pdf";

// The first word or prefix of `query` in a clause that is not excluded, or an
// empty text.
QString findTermOf(const QString &query) {
  const auto parsed = SearchQuery::parse(query);
  if (!parsed) {
    return {};
  }
  for (const SearchClause &clause : parsed->clauses()) {
    if (clause.excluded) {
      continue;
    }
    for (const SearchTerm &term : clause.terms) {
      if (term.kind == SearchTerm::Kind::Word ||
          term.kind == SearchTerm::Kind::Prefix) {
        return term.text;
      }
    }
  }
  return {};
}

} // namespace

SearchController::SearchController(QObject *parent)
    : QObject(parent), m_results(this) {}

Workspace *SearchController::workspace() const { return m_results.workspace(); }

void SearchController::setWorkspace(Workspace *workspace) {
  const Workspace *previous = m_results.workspace();
  if (workspace == previous) {
    return;
  }
  if (previous != nullptr) {
    disconnect(previous, nullptr, this, nullptr);
  }
  m_results.setWorkspace(workspace);
  if (workspace != nullptr) {
    connect(workspace, &Workspace::searchRequested, this,
            &SearchController::answer);
    connect(workspace, &Workspace::folderChanged, this,
            &SearchController::close);
    connect(workspace, &Workspace::repositoryChanged, this,
            &SearchController::close);
  }
  Q_EMIT workspaceChanged();
}

AppConfiguration *SearchController::configuration() const {
  return m_configuration;
}

void SearchController::setConfiguration(AppConfiguration *configuration) {
  if (configuration == m_configuration) {
    return;
  }
  if (m_configuration) {
    disconnect(m_configuration, nullptr, this, nullptr);
  }
  m_configuration = configuration;
  if (m_configuration) {
    connect(m_configuration, &AppConfiguration::sortChanged, this,
            &SearchController::refine);
  }
  Q_EMIT configurationChanged();
}

SearchResultModel *SearchController::results() { return &m_results; }

bool SearchController::isActive() const { return m_active; }

QString SearchController::text() const { return m_text; }

void SearchController::setText(const QString &text) {
  if (text != m_text) {
    m_text = text;
    Q_EMIT textChanged();
  }
}

bool SearchController::currentFolder() const { return m_currentFolder; }

void SearchController::setCurrentFolder(bool currentFolder) {
  if (currentFolder != m_currentFolder) {
    m_currentFolder = currentFolder;
    Q_EMIT filtersChanged();
    refine();
  }
}

QStringList SearchController::tags() const { return m_tags; }

QString SearchController::author() const { return m_author; }

QString SearchController::attribute() const {
  return m_attribute ? m_attribute->attribute + u": "_s + m_attribute->value
                     : QString();
}

void SearchController::begin() { setActive(true); }

void SearchController::start() {
  m_query = m_text;
  setActive(true);
  m_results.setSearch(hasNoTerm() ? std::nullopt : search());
}

void SearchController::close() {
  setActive(false);
  clear();
  m_results.setSearch(std::nullopt);
}

void SearchController::removeTag(const QString &tag) {
  const QString key = comparisonKey(tag);
  if (m_tags.removeIf([&key](const QString &other) {
        return comparisonKey(other) == key;
      }) > 0) {
    Q_EMIT filtersChanged();
    refine();
  }
}

void SearchController::removeAuthor() {
  if (!m_author.isEmpty()) {
    m_author.clear();
    Q_EMIT filtersChanged();
    refine();
  }
}

void SearchController::removeAttribute() {
  if (m_attribute) {
    m_attribute.reset();
    Q_EMIT filtersChanged();
    refine();
  }
}

void SearchController::openResult(int row) {
  const QString path = m_results.pathAt(row);
  if (workspace() == nullptr || path.isEmpty()) {
    return;
  }
  const DocumentFormat *format = workspace()->formats().formatOf(nameOf(path));
  const QString term = format != nullptr && format->id() == pdfFormatId
                           ? findTermOf(m_query)
                           : QString();
  if (term.isEmpty()) {
    workspace()->setDocumentPath(path);
    return;
  }
  // PDF-11: the view finds the term.
  workspace()->openDocument(path, u"search="_s + term);
}

void SearchController::answer(const QString &attribute, const QString &value) {
  const bool onScreen =
      m_active && m_results.state() != SearchResultModel::State::Idle;
  if (attribute == u"tags"_s && onScreen) {
    if (!hasTag(m_tags, value)) {
      m_tags.append(value);
      Q_EMIT filtersChanged();
    }
    refine();
  } else {
    clear();
    if (attribute == u"tags"_s) {
      m_tags = {value};
    } else if (attribute == u"authors"_s) {
      m_author = value;
    } else {
      m_attribute = AttributeValue{.attribute = attribute, .value = value};
    }
    Q_EMIT filtersChanged();
    start();
  }
  Q_EMIT requested();
}

void SearchController::refine() {
  if (!m_active || m_results.state() == SearchResultModel::State::Idle) {
    return;
  }
  m_results.setSearch(hasNoTerm() ? std::nullopt : search());
}

bool SearchController::hasNoTerm() const {
  return m_query.trimmed().isEmpty() && m_tags.isEmpty() &&
         m_author.isEmpty() && !m_attribute;
}

std::optional<NoteSearch> SearchController::search() const {
  if (workspace() == nullptr || !m_configuration) {
    return std::nullopt;
  }
  QList<SearchTerm> filters;
  filters.reserve(m_tags.size() + 2);
  for (const QString &tag : m_tags) {
    filters.append(
        {.kind = SearchTerm::Kind::Tag, .text = comparisonKey(tag), .key = {}});
  }
  if (!m_author.isEmpty()) {
    filters.append({.kind = SearchTerm::Kind::Author,
                    .text = comparisonKey(m_author),
                    .key = {}});
  }
  if (m_attribute) {
    filters.append({.kind = SearchTerm::Kind::Attribute,
                    .text = m_attribute->value,
                    .key = m_attribute->attribute});
  }
  return NoteSearch{.text = m_query,
                    .filters = filters,
                    .folder =
                        m_currentFolder ? workspace()->folder() : QString(),
                    .order = m_configuration->noteOrder()};
}

void SearchController::setActive(bool active) {
  if (active != m_active) {
    m_active = active;
    Q_EMIT activeChanged();
  }
}

void SearchController::clear() {
  m_query.clear();
  setText({});
  m_currentFolder = false;
  m_tags.clear();
  m_author.clear();
  m_attribute.reset();
  Q_EMIT filtersChanged();
}
