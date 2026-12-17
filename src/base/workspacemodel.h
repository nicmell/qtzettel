#pragma once

#include "workspace.h"

#include <QAbstractListModel>
#include <QFlags>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <type_traits>

// A list model that reads the open repository of a workspace. It loads again
// when the workspace changes and on each signal of the workspace that it
// names.
class WorkspaceModel : public QAbstractListModel {
  Q_OBJECT
  QML_ANONYMOUS
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)

public:
  // The signals of the workspace that start a load.
  enum class Reload {
    Repository = 0x1,
    Folder = 0x2,
    Notes = 0x4,
    Note = 0x8,
    Bin = 0x10,
    // A change of the documents that names no path. A change with paths, such
    // as a save, adds no folder and removes none.
    Folders = 0x20,
  };
  Q_DECLARE_FLAGS(Reloads, Reload)

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);

Q_SIGNALS:
  void workspaceChanged();

protected:
  WorkspaceModel(QObject *parent, Reloads reloads);

  int startLoad();
  [[nodiscard]] bool isLatest(int load) const;
  // LST-07: true for a load that a change of named documents or a read again
  // of the open document started, with no reset unanswered before it. Its
  // rows go on screen through updateRows(), with no reset.
  [[nodiscard]] bool keepsRows(int load) const;

  // Makes `rows` equal to `newRows` with a signal for each row that changes,
  // moves, comes or goes. `keyOf` gives the key of a row, such as the path of
  // a document. Rows with equal keys are one row. True when a row moved, came
  // or went.
  template <typename Row, typename KeyOf>
  bool updateRows(QList<Row> &rows, const QList<Row> &newRows, KeyOf keyOf) {
    bool moved = removeGoneRows(rows, newRows, keyOf);
    for (int row = 0; row < newRows.size(); ++row) {
      moved = placeRow(rows, row, newRows.at(row), keyOf) || moved;
    }
    if (rows.size() > newRows.size()) {
      beginRemoveRows({}, static_cast<int>(newRows.size()),
                      static_cast<int>(rows.size()) - 1);
      rows.resize(newRows.size());
      endRemoveRows();
      moved = true;
    }
    return moved;
  }

private:
  // Removes the rows whose key `newRows` does not have.
  template <typename Row, typename KeyOf>
  bool removeGoneRows(QList<Row> &rows, const QList<Row> &newRows,
                      KeyOf keyOf) {
    QSet<std::decay_t<decltype(keyOf(newRows.front()))>> newKeys;
    newKeys.reserve(newRows.size());
    for (const Row &row : newRows) {
      newKeys.insert(keyOf(row));
    }
    bool removed = false;
    for (auto row = static_cast<int>(rows.size()) - 1; row >= 0; --row) {
      if (!newKeys.contains(keyOf(rows.at(row)))) {
        beginRemoveRows({}, row, row);
        rows.removeAt(row);
        endRemoveRows();
        removed = true;
      }
    }
    return removed;
  }

  // Puts `wanted` at `row`: the row with its key moves up from below, or a
  // new row comes. True when a row moved or came.
  template <typename Row, typename KeyOf>
  bool placeRow(QList<Row> &rows, int row, const Row &wanted, KeyOf keyOf) {
    const auto key = keyOf(wanted);
    if (row < rows.size() && keyOf(rows.at(row)) == key) {
      if (!(rows.at(row) == wanted)) {
        rows[row] = wanted;
        Q_EMIT dataChanged(index(row), index(row));
      }
      return false;
    }
    int from = row + 1;
    while (from < rows.size() && keyOf(rows.at(from)) != key) {
      ++from;
    }
    if (from >= rows.size()) {
      beginInsertRows({}, row, row);
      rows.insert(row, wanted);
      endInsertRows();
      return true;
    }
    beginMoveRows({}, from, from, {}, row);
    rows.move(from, row);
    endMoveRows();
    if (!(rows.at(row) == wanted)) {
      rows[row] = wanted;
      Q_EMIT dataChanged(index(row), index(row));
    }
    return true;
  }

  virtual void load();
  void connectWorkspace();
  void documentsChanged(const QStringList &paths);
  void documentChanged();

  QPointer<Workspace> m_workspace;
  Reloads m_reloads;
  int m_load = 0;
  // The load that keepsRows() answers true for.
  int m_keptLoad = 0;
  // The last load that resets the rows.
  int m_resetLoad = 0;
  // The last load whose answer came: isLatest() was true for it.
  mutable int m_answeredLoad = 0;
  bool m_keepingRows = false;
  // The open document at the last load of Reload::Note.
  QString m_document;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(WorkspaceModel::Reloads)
