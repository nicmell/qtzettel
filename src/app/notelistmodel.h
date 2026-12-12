#pragma once

#include "appconfiguration.h"
#include "workspace.h"

#include <QAbstractListModel>
#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QPointer>
#include <QString>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// NAV-01: the rows of the current folder of a workspace. Its folders come
// first, then its notes with the pinned ones on top, then its other files when
// the configuration shows them.
class NoteListModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(AppConfiguration *configuration READ configuration WRITE
                 setConfiguration NOTIFY configurationChanged REQUIRED FINAL)

public:
  enum class Kind { Folder, Note, File };
  Q_ENUM(Kind)
  enum Role {
    KindRole = Qt::UserRole + 1,
    PathRole,
    NameRole,
    TitleRole,
    PreviewRole,
    DateRole,
    PinnedRole,
    BookmarkedRole,
  };

  explicit NoteListModel(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] AppConfiguration *configuration() const;
  void setConfiguration(AppConfiguration *configuration);

  // Opens the folder or the note of `row`, or a file in the app of the
  // system.
  Q_INVOKABLE void open(int row);
  Q_INVOKABLE void refresh();

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void workspaceChanged();
  void configurationChanged();
  void failed(const QString &message);

private:
  struct Row {
    Kind kind = Kind::Note;
    QString path;
    QString name;
    QString title;
    QString preview;
    QDateTime modified;
    bool pinned = false;
    bool bookmarked = false;
  };

  void load();
  void show(const FolderContent &content);

  QPointer<Workspace> m_workspace;
  QPointer<AppConfiguration> m_configuration;
  QList<Row> m_rows;
  // The number of the last load. An answer to an older load is dropped.
  int m_load = 0;
};
