#include "outlinemodel.h"

OutlineModel::OutlineModel(QObject *parent) : QAbstractListModel(parent) {}

Workspace *OutlineModel::workspace() const { return m_workspace; }

void OutlineModel::setWorkspace(Workspace *workspace) {
  if (workspace == m_workspace) {
    return;
  }
  if (m_workspace) {
    disconnect(m_workspace, nullptr, this, nullptr);
  }
  m_workspace = workspace;
  if (m_workspace) {
    connect(m_workspace, &Workspace::documentChanged, this,
            &OutlineModel::load);
  }
  Q_EMIT workspaceChanged();
  load();
}

int OutlineModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : static_cast<int>(m_headings.size());
}

QVariant OutlineModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid |
                             CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const NoteHeading &heading = m_headings.at(index.row());
  switch (role) {
  case Qt::DisplayRole:
  case TitleRole:
    return heading.text;
  case LevelRole:
    return heading.level;
  case LineRole:
    return heading.line;
  default:
    return {};
  }
}

QHash<int, QByteArray> OutlineModel::roleNames() const {
  return {{TitleRole, "title"}, {LevelRole, "level"}, {LineRole, "line"}};
}

void OutlineModel::load() {
  beginResetModel();
  m_headings = m_workspace ? m_workspace->note().metadata.headings
                           : QList<NoteHeading>();
  endResetModel();
}
