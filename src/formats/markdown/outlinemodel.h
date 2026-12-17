#pragma once

#include "notemetadata.h"
#include "notesession.h"

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QPointer>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// NAV-27: the headings of the note of a session. NAV-28: a code block
// holds none.
class OutlineModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(NoteSession *session READ session WRITE setSession NOTIFY
                 sessionChanged REQUIRED FINAL)

public:
  enum Role {
    TitleRole = Qt::UserRole + 1,
    // 1 to 6.
    LevelRole,
    // The 0-based line of the heading in the note.
    LineRole,
  };

  explicit OutlineModel(QObject *parent = nullptr);

  [[nodiscard]] NoteSession *session() const;
  void setSession(NoteSession *session);

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void sessionChanged();

private:
  void load();

  QPointer<NoteSession> m_session;
  QList<NoteHeading> m_headings;
};
