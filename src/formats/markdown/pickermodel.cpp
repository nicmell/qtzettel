#include "pickermodel.h"

#include "fileoperations.h"
#include "linkformatter.h"
#include "snippetstore.h"
#include "textkey.h"

#include <QCollator>

#include <algorithm>

using namespace Qt::StringLiterals;

PickerModel::PickerModel(QObject *parent) : WorkspaceModel(parent, Reloads()) {}

PickerModel::Kind PickerModel::kindOf(Trigger trigger) {
  switch (trigger) {
  case Trigger::Tag:
    return Kind::Tags;
  case Trigger::Author:
    return Kind::Authors;
  case Trigger::Snippet:
    return Kind::Snippets;
  case Trigger::NoteLink:
    return Kind::Notes;
  }
  return Kind::Notes;
}

AppConfiguration *PickerModel::configuration() const { return m_configuration; }

void PickerModel::setConfiguration(AppConfiguration *configuration) {
  if (configuration == m_configuration) {
    return;
  }
  m_configuration = configuration;
  Q_EMIT configurationChanged();
}

PickerModel::Kind PickerModel::kind() const { return m_kind; }

void PickerModel::setKind(Kind kind) {
  if (kind == m_kind) {
    return;
  }
  // Drops the answer of a load of the other kind.
  startLoad();
  beginResetModel();
  m_kind = kind;
  m_items.clear();
  m_rows.clear();
  m_loaded = false;
  endResetModel();
  Q_EMIT kindChanged();
}

QString PickerModel::filter() const { return m_filter; }

void PickerModel::setFilter(const QString &filter) {
  if (filter == m_filter) {
    return;
  }
  beginResetModel();
  m_filter = filter;
  m_rows = matchingRows();
  endResetModel();
  Q_EMIT filterChanged();
}

void PickerModel::reload() {
  if (workspace() == nullptr) {
    return;
  }
  const int load = startLoad();
  // The row that creates a note waits for the notes.
  beginResetModel();
  m_loaded = false;
  endResetModel();
  switch (m_kind) {
  case Kind::Notes:
    loadNotes(load);
    break;
  case Kind::Tags:
  case Kind::Authors:
    loadAttributes(load);
    break;
  case Kind::Snippets:
    loadSnippets(load);
    break;
  }
}

QString PickerModel::insertionAt(int row) const {
  if (row < 0 || row >= m_rows.size() || workspace() == nullptr ||
      !m_configuration) {
    return {};
  }
  const Item &item = m_items.at(m_rows.at(row));
  switch (m_kind) {
  case Kind::Notes:
    return LinkFormatter::noteLink(
        {.path = item.detail, .title = item.text, .isNote = item.isNote},
        workspace()->documentPath(), m_configuration->linkFormat(),
        m_configuration->linksFromRoot());
  case Kind::Tags:
    // A tag with a space ends with a # too.
    return u'#' + item.text + (item.text.contains(u' ') ? u"#"_s : QString());
  case Kind::Authors:
    return u'@' + item.text;
  case Kind::Snippets:
    // SNIP-02
    return SnippetStore::expand(item.detail, workspace()->now());
  }
  return {};
}

bool PickerModel::createsAt(int row) const { return row == 0 && creates(); }

int PickerModel::rowCount(const QModelIndex &parent) const {
  if (parent.isValid()) {
    return 0;
  }
  return creates() ? 1 : static_cast<int>(m_rows.size());
}

QVariant PickerModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  if (creates()) {
    switch (role) {
    case TextRole:
      return tr("Create note “%1”").arg(m_filter.trimmed());
    case DetailRole:
      return QString();
    case CreatesRole:
      return true;
    default:
      return {};
    }
  }
  const Item &item = m_items.at(m_rows.at(index.row()));
  switch (role) {
  case TextRole:
    return item.text;
  case DetailRole:
    return item.detail;
  case CreatesRole:
    return false;
  default:
    return {};
  }
}

QHash<int, QByteArray> PickerModel::roleNames() const {
  return {
      {TextRole, "label"}, {DetailRole, "detail"}, {CreatesRole, "creates"}};
}

void PickerModel::loadNotes(int load) {
  workspace()->allNotes().then(
      this, [this, load](
                const std::expected<QList<IndexedDocument>, QString> &notes) {
        if (!notes) {
          Q_EMIT failed(notes.error());
          return;
        }
        QList<Item> items;
        items.reserve(notes->size());
        for (const IndexedDocument &note : *notes) {
          const DocumentFormat *format =
              workspace() != nullptr
                  ? workspace()->formats().format(note.format)
                  : nullptr;
          items.append({.text = note.title,
                        .detail = note.path,
                        .isNote = format == nullptr || format->isNote()});
        }
        take(load, std::move(items));
      });
}

void PickerModel::loadAttributes(int load) {
  workspace()->attributes({}).then(
      this,
      [this, load](const std::expected<AttributeContent, QString> &content) {
        if (!content) {
          Q_EMIT failed(content.error());
          return;
        }
        QList<Item> items;
        if (m_kind == Kind::Tags) {
          items.reserve(content->tags.size());
          for (const TagCount &tag : content->tags) {
            items.append({.text = tag.display, .detail = {}});
          }
        } else {
          items.reserve(content->authors.size());
          for (const NoteName &author : content->authors) {
            items.append({.text = author.display, .detail = {}});
          }
        }
        take(load, std::move(items));
      });
}

void PickerModel::loadSnippets(int load) {
  workspace()
      ->appWork<QList<Snippet>>(
          [](const AppPaths &paths) { return SnippetStore::load(paths); })
      .then(this, [this, load](
                      const std::expected<QList<Snippet>, QString> &snippets) {
        if (!snippets) {
          Q_EMIT failed(snippets.error());
          return;
        }
        QList<Item> items;
        items.reserve(snippets->size());
        for (const Snippet &snippet : *snippets) {
          items.append({.text = snippet.name, .detail = snippet.expansion});
        }
        take(load, std::move(items));
      });
}

void PickerModel::take(int load, QList<Item> items) {
  if (!isLatest(load)) {
    return;
  }
  const QCollator collator;
  std::ranges::sort(items, [&collator](const Item &left, const Item &right) {
    return collator.compare(left.text, right.text) < 0;
  });
  beginResetModel();
  m_items = std::move(items);
  m_loaded = true;
  m_rows = matchingRows();
  endResetModel();
}

QList<qsizetype> PickerModel::matchingRows() const {
  QList<qsizetype> rows;
  rows.reserve(m_items.size());
  const QString key = comparisonKey(m_filter.trimmed());
  for (qsizetype index = 0; index < m_items.size(); ++index) {
    const Item &item = m_items.at(index);
    // A note matches by its title or by its file name.
    const bool matches = comparisonKey(item.text).contains(key) ||
                         (m_kind == Kind::Notes &&
                          comparisonKey(nameOf(item.detail)).contains(key));
    if (matches) {
      rows.append(index);
    }
  }
  return rows;
}

bool PickerModel::creates() const {
  return m_kind == Kind::Notes && m_loaded && m_rows.isEmpty() &&
         !m_filter.trimmed().isEmpty();
}
