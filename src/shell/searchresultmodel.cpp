#include "searchresultmodel.h"

#include <QLocale>

#include <utility>

using namespace Qt::StringLiterals;

namespace {

QString richSnippetOf(const SearchResult &result) {
  const QString text =
      result.snippet.isEmpty() ? result.document.preview : result.snippet;
  QString rich = text.simplified().toHtmlEscaped();
  rich.replace(snippetMatchStart, u"<b>"_s);
  rich.replace(snippetMatchEnd, u"</b>"_s);
  return rich;
}

} // namespace

SearchResultModel::SearchResultModel(QObject *parent)
    : WorkspaceModel(parent, Reload::Repository | Reload::Notes) {}

SearchResultModel::State SearchResultModel::state() const { return m_state; }

QString SearchResultModel::errorMessage() const { return m_error; }

int SearchResultModel::count() const {
  return static_cast<int>(m_results.size());
}

void SearchResultModel::setSearch(const std::optional<NoteSearch> &search) {
  m_search = search;
  load();
}

QString SearchResultModel::pathAt(int row) const {
  return row >= 0 && row < m_results.size() ? m_results.at(row).document.path
                                            : QString();
}

int SearchResultModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_results.size());
}

QVariant SearchResultModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const SearchResult &result = m_results.at(index.row());
  switch (role) {
  case PathRole:
    return result.document.path;
  case Qt::DisplayRole:
  case TitleRole:
    return result.document.title;
  case SnippetRole:
    return richSnippetOf(result);
  case DateRole:
    return QLocale().toString(result.document.modified, u"d MMM yyyy");
  default:
    return {};
  }
}

QHash<int, QByteArray> SearchResultModel::roleNames() const {
  return {{PathRole, "path"},
          {TitleRole, "title"},
          {SnippetRole, "snippet"},
          {DateRole, "date"}};
}

void SearchResultModel::load() {
  const int load = startLoad();
  const std::optional<NoteSearch> search = m_search;
  if (!search || workspace() == nullptr ||
      workspace()->repositoryId().isEmpty()) {
    if (m_state != State::Idle || !m_results.isEmpty()) {
      show(State::Idle, {}, {}, false);
    }
    return;
  }
  if (!keepsRows(load) && m_state != State::Running) {
    m_state = State::Running;
    Q_EMIT stateChanged();
  }
  workspace()->search(*search).then(
      this,
      [this, load](const std::expected<QList<SearchResult>, QString> &found) {
        if (!isLatest(load)) {
          return;
        }
        if (!found) {
          show(State::Error, {}, found.error(), false);
          return;
        }
        show(State::Results, *found, {}, keepsRows(load));
      });
}

void SearchResultModel::show(State state, QList<SearchResult> results,
                             const QString &error, bool keepsRows) {
  if (keepsRows) {
    updateRows(m_results, results,
               [](const SearchResult &result) { return result.document.path; });
  } else {
    beginResetModel();
    m_results = std::move(results);
    endResetModel();
  }
  m_state = state;
  m_error = error;
  Q_EMIT stateChanged();
}
