#pragma once

#include "documentindex.h"
#include "workspace.h"
#include "workspacemodel.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QString>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

// SRCH-07: the notes that a search of the open repository found. It runs the
// search again when the notes change, and drops the answer of a search that a
// later one replaced.
class SearchResultModel : public WorkspaceModel {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("SearchController makes the results")
  Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")
  Q_PROPERTY(State state READ state NOTIFY stateChanged FINAL)
  // The error of the last search, or an empty text.
  Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY stateChanged FINAL)
  Q_PROPERTY(int count READ count NOTIFY stateChanged FINAL)

public:
  enum class State { Idle, Running, Results, Error };
  Q_ENUM(State)
  enum Role {
    PathRole = Qt::UserRole + 1,
    TitleRole,
    // Rich text: the text of the snippet of the index, escaped, with each
    // match in bold. Without a snippet, the preview of the note.
    SnippetRole,
    DateRole,
  };

  explicit SearchResultModel(QObject *parent = nullptr);

  [[nodiscard]] State state() const;
  [[nodiscard]] QString errorMessage() const;
  [[nodiscard]] int count() const;
  // Runs `search`, or with no search shows no results.
  void setSearch(const std::optional<NoteSearch> &search);
  [[nodiscard]] QString pathAt(int row) const;

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void stateChanged();

private:
  void load() override;
  void show(State state, QList<SearchResult> results, const QString &error,
            bool keepsRows);

  std::optional<NoteSearch> m_search;
  QList<SearchResult> m_results;
  State m_state = State::Idle;
  QString m_error;
};
