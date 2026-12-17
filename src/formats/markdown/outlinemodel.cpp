#include "outlinemodel.h"

OutlineModel::OutlineModel(QObject *parent) : QAbstractListModel(parent) {}

NoteSession *OutlineModel::session() const { return m_session; }

void OutlineModel::setSession(NoteSession *session) {
  if (session == m_session) {
    return;
  }
  if (m_session) {
    disconnect(m_session, nullptr, this, nullptr);
  }
  m_session = session;
  if (m_session) {
    connect(m_session, &NoteSession::noteChanged, this, &OutlineModel::load);
  }
  Q_EMIT sessionChanged();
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
  m_headings =
      m_session ? m_session->note().metadata.headings : QList<NoteHeading>();
  endResetModel();
}
