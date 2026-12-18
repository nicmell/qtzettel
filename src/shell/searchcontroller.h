#pragma once

#include "appconfiguration.h"
#include "searchresultmodel.h"
#include "workspace.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

// SRCH-02 to SRCH-09: the search of the notes list. It holds the text of the
// field and the filters of the chips, and answers the searches that the other
// parts ask the workspace for.
class SearchController : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(AppConfiguration *configuration READ configuration WRITE
                 setConfiguration NOTIFY configurationChanged REQUIRED FINAL)
  Q_PROPERTY(SearchResultModel *results READ results CONSTANT FINAL)
  // The search shows in place of the folder list.
  Q_PROPERTY(bool active READ isActive NOTIFY activeChanged FINAL)
  // The text of the field. A change starts no search.
  Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged FINAL)
  // SRCH-06: only the notes of the current folder and of its subfolders.
  Q_PROPERTY(bool currentFolder READ currentFolder WRITE setCurrentFolder NOTIFY
                 filtersChanged FINAL)
  // SRCH-05: tags that each result has, as the request named them.
  Q_PROPERTY(QStringList tags READ tags NOTIFY filtersChanged FINAL)
  // An author of each result, or an empty text.
  Q_PROPERTY(QString author READ author NOTIFY filtersChanged FINAL)
  // A value of a key of the frontmatter that each result has, as
  // "key: value", or an empty text.
  Q_PROPERTY(QString attribute READ attribute NOTIFY filtersChanged FINAL)

public:
  explicit SearchController(QObject *parent = nullptr);

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] AppConfiguration *configuration() const;
  void setConfiguration(AppConfiguration *configuration);
  [[nodiscard]] SearchResultModel *results();
  [[nodiscard]] bool isActive() const;
  [[nodiscard]] QString text() const;
  void setText(const QString &text);
  [[nodiscard]] bool currentFolder() const;
  void setCurrentFolder(bool currentFolder);
  [[nodiscard]] QStringList tags() const;
  [[nodiscard]] QString author() const;
  [[nodiscard]] QString attribute() const;

  // Shows the search, with no search run.
  Q_INVOKABLE void begin();
  // SRCH-02: searches for the text and the filters.
  Q_INVOKABLE void start();
  // Hides the search, and forgets its text and its filters. A change of the
  // folder or of the repository closes it too.
  Q_INVOKABLE void close();
  Q_INVOKABLE void removeTag(const QString &tag);
  Q_INVOKABLE void removeAuthor();
  Q_INVOKABLE void removeAttribute();
  Q_INVOKABLE void openResult(int row);

Q_SIGNALS:
  void workspaceChanged();
  void configurationChanged();
  void activeChanged();
  void textChanged();
  void filtersChanged();
  // A request of another part started a search, or narrowed the one on
  // screen.
  void requested();

private:
  // NAV-24 and TAG-09
  void answer(const QString &attribute, const QString &value);
  // With results on screen, searches again with the new filters.
  void refine();
  // The search of the last text that start() took, with the filters. None
  // without a workspace or a configuration.
  [[nodiscard]] std::optional<NoteSearch> search() const;
  // The query, the chips and the attribute are all empty.
  [[nodiscard]] bool hasNoTerm() const;
  void setActive(bool active);
  void clear();

  QPointer<AppConfiguration> m_configuration;
  SearchResultModel m_results;
  bool m_active = false;
  QString m_text;
  // The text of the last start().
  QString m_query;
  bool m_currentFolder = false;
  QStringList m_tags;
  QString m_author;
  std::optional<AttributeValue> m_attribute;
};
