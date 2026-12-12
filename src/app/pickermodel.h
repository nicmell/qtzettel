#pragma once

#include "appconfiguration.h"
#include "triggerdetector.h"
#include "workspace.h"

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// EDIT-15 and EDIT-16: the rows of a picker of edit mode. The text that the
// user typed after the trigger filters them.
class PickerModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(AppConfiguration *configuration READ configuration WRITE
                 setConfiguration NOTIFY configurationChanged REQUIRED FINAL)
  Q_PROPERTY(Kind kind READ kind WRITE setKind NOTIFY kindChanged FINAL)
  Q_PROPERTY(
      QString filter READ filter WRITE setFilter NOTIFY filterChanged FINAL)

public:
  enum class Kind { Notes, Tags, Authors, Snippets };
  Q_ENUM(Kind)

  enum Role {
    TextRole = Qt::UserRole + 1,
    DetailRole,
    // EDIT-16: the row makes the note of the filter.
    CreatesRole,
  };

  explicit PickerModel(QObject *parent = nullptr);

  [[nodiscard]] static Kind kindOf(Trigger trigger);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] AppConfiguration *configuration() const;
  void setConfiguration(AppConfiguration *configuration);
  [[nodiscard]] Kind kind() const;
  void setKind(Kind kind);
  [[nodiscard]] QString filter() const;
  void setFilter(const QString &filter);

  // Reads the items of the kind again, for a picker that opens.
  Q_INVOKABLE void reload();
  // The text that `row` puts in the note: a note link, a tag, an author, or
  // the expansion of a snippet at this time.
  Q_INVOKABLE [[nodiscard]] QString insertionAt(int row) const;
  // EDIT-16: true for the row that makes the note of the filter.
  Q_INVOKABLE [[nodiscard]] bool createsAt(int row) const;

  [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex &index,
                              int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
  void workspaceChanged();
  void configurationChanged();
  void kindChanged();
  void filterChanged();
  void failed(const QString &message);

private:
  struct Item {
    QString text;
    // The path of a note, or the expansion of a snippet.
    QString detail;
  };

  void loadNotes(int load);
  void loadAttributes(int load);
  void loadSnippets(int load);
  // The items of the load `load`, unless a later load started.
  void take(int load, QList<Item> items);
  [[nodiscard]] QList<qsizetype> matchingRows() const;
  [[nodiscard]] bool creates() const;

  QPointer<Workspace> m_workspace;
  QPointer<AppConfiguration> m_configuration;
  Kind m_kind = Kind::Notes;
  QString m_filter;
  QList<Item> m_items;
  // The items that the filter keeps.
  QList<qsizetype> m_rows;
  bool m_loaded = false;
  // The number of the last load. An answer of an older load is dropped.
  int m_load = 0;
};
