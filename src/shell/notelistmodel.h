#pragma once

#include "appconfiguration.h"
#include "formatviews.h"
#include "workspacemodel.h"

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// NAV-01: the rows of the current folder of a workspace, and the actions on
// them. Its folders come first, then its documents with the pinned notes on
// top, then its other files when the configuration shows them.
class NoteListModel : public WorkspaceModel {
  Q_OBJECT
  QML_ELEMENT
  Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")
  Q_PROPERTY(AppConfiguration *configuration READ configuration WRITE
                 setConfiguration NOTIFY configurationChanged REQUIRED FINAL)
  Q_PROPERTY(FormatViews *formats READ formats WRITE setFormats NOTIFY
                 formatsChanged REQUIRED FINAL)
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
  // The ID of the format of notes, or an empty ID with no workspace.
  Q_PROPERTY(
      QString noteFormatId READ noteFormatId NOTIFY workspaceChanged FINAL)

public:
  // LST-01: a document is a file of a registered format.
  enum class Kind { Folder, Document, File };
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
    // The icon of the format of a document, or of a file.
    FormatIconRole,
    // D25: a note has pin and bookmark.
    IsNoteRole,
  };

  explicit NoteListModel(QObject *parent = nullptr);

  [[nodiscard]] AppConfiguration *configuration() const;
  void setConfiguration(AppConfiguration *configuration);
  [[nodiscard]] FormatViews *formats() const;
  void setFormats(FormatViews *formats);

  // NAV-13
  [[nodiscard]] int selectionCount() const;
  // In the order of the rows.
  [[nodiscard]] QStringList selectedPaths() const;
  [[nodiscard]] bool selectionHasNote() const;
  [[nodiscard]] bool selectionPinned() const;
  [[nodiscard]] bool selectionBookmarked() const;
  [[nodiscard]] QString noteFormatId() const;
  Q_INVOKABLE void toggleSelected(int row);
  Q_INVOKABLE void clearSelection();

  // Opens the folder of `row`, or its document in the pane when its format has
  // a view, else in the app of the system.
  Q_INVOKABLE void open(int row);
  Q_INVOKABLE [[nodiscard]] QString pathAt(int row) const;
  Q_INVOKABLE [[nodiscard]] bool isFolderAt(int row) const;
  // -1 when no row has `path`.
  Q_INVOKABLE [[nodiscard]] int rowOf(const QString &path) const;
  // The name that a rename starts from: a document without its extension.
  Q_INVOKABLE [[nodiscard]] QString editableNameAt(int row) const;
  Q_INVOKABLE void refresh();
  // The file name that createDocument() gives a document of `formatId` with
  // `title`.
  Q_INVOKABLE [[nodiscard]] QString
  newDocumentFileName(const QString &formatId, const QString &title) const;
  // NOTE-04: makes a document of `formatId` in the open folder, and opens it.
  Q_INVOKABLE void createDocument(const QString &formatId,
                                  const QString &title);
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
  void configurationChanged();
  void formatsChanged();
  void selectionChanged();
  void failed(const QString &message);

private:
  struct Row {
    Kind kind = Kind::Document;
    QString path;
    QString name;
    QString title;
    QString preview;
    QDateTime modified;
    bool pinned = false;
    bool bookmarked = false;
    // The ID of the format of a document.
    QString format;
    bool isNote = false;

    friend bool operator==(const Row &, const Row &) = default;
  };

  void load() override;
  void show(const FolderContent &content, bool keepsRows);
  // The selected notes.
  [[nodiscard]] QList<const Row *> selectedNotes() const;
  [[nodiscard]] QStringList notePathsIn(const QStringList &paths) const;

  QPointer<AppConfiguration> m_configuration;
  QPointer<FormatViews> m_formats;
  QList<Row> m_rows;
  // The names of the folder, also of the files that the list leaves out.
  QStringList m_names;
  QSet<QString> m_selected;
};
