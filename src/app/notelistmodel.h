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
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// NAV-01: the rows of the current folder of a workspace, and the actions on
// them. Its folders come first, then its notes with the pinned ones on top,
// then its other files when the configuration shows them.
class NoteListModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(AppConfiguration *configuration READ configuration WRITE
                 setConfiguration NOTIFY configurationChanged REQUIRED FINAL)
  Q_PROPERTY(
      int selectionCount READ selectionCount NOTIFY selectionChanged FINAL)
  Q_PROPERTY(QStringList selectedPaths READ selectedPaths NOTIFY
                 selectionChanged FINAL)
  Q_PROPERTY(
      bool selectionHasNote READ selectionHasNote NOTIFY selectionChanged FINAL)
  // True when each selected note is pinned.
  Q_PROPERTY(
      bool selectionPinned READ selectionPinned NOTIFY selectionChanged FINAL)
  Q_PROPERTY(bool selectionBookmarked READ selectionBookmarked NOTIFY
                 selectionChanged FINAL)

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
    SelectedRole,
  };

  explicit NoteListModel(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] AppConfiguration *configuration() const;
  void setConfiguration(AppConfiguration *configuration);

  // NAV-13
  [[nodiscard]] int selectionCount() const;
  // In the order of the rows.
  [[nodiscard]] QStringList selectedPaths() const;
  [[nodiscard]] bool selectionHasNote() const;
  [[nodiscard]] bool selectionPinned() const;
  [[nodiscard]] bool selectionBookmarked() const;
  Q_INVOKABLE void toggleSelected(int row);
  Q_INVOKABLE void clearSelection();

  // Opens the folder or the note of `row`, or a file in the app of the
  // system.
  Q_INVOKABLE void open(int row);
  Q_INVOKABLE [[nodiscard]] QString pathAt(int row) const;
  // -1 when no row has `path`.
  Q_INVOKABLE [[nodiscard]] int rowOf(const QString &path) const;
  // The name that a rename starts from: a note without its extension.
  Q_INVOKABLE [[nodiscard]] QString editableNameAt(int row) const;
  Q_INVOKABLE void refresh();
  // The file name that createNote() gives a note with `title`.
  Q_INVOKABLE [[nodiscard]] QString newNoteFileName(const QString &title) const;
  Q_INVOKABLE void createNote(const QString &title);
  Q_INVOKABLE void createFleetingNote();
  Q_INVOKABLE void makeFolder(const QString &name);
  // NOTE-08 and NOTE-11: `newName` as the user typed it.
  Q_INVOKABLE void rename(const QString &path, const QString &newName);
  Q_INVOKABLE void moveToBin(const QStringList &paths);
  // Q-14: the keys pin and bookmark of the frontmatter, in the notes among
  // `paths`.
  Q_INVOKABLE void setPinned(const QStringList &paths, bool pinned);
  Q_INVOKABLE void setBookmarked(const QStringList &paths, bool bookmarked);

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void workspaceChanged();
  void configurationChanged();
  void selectionChanged();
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
  // The selected notes.
  [[nodiscard]] QList<const Row *> selectedNotes() const;
  [[nodiscard]] QStringList notePathsIn(const QStringList &paths) const;

  QPointer<Workspace> m_workspace;
  QPointer<AppConfiguration> m_configuration;
  QList<Row> m_rows;
  // The names of the folder, also of the files that the list leaves out.
  QStringList m_names;
  QSet<QString> m_selected;
  // The number of the last load. An answer to an older load is dropped.
  int m_load = 0;
};
