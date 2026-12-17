#pragma once

#include "documentindex.h"
#include "githubclient.h"
#include "linkformatter.h"

#include <QObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

// The configuration items of the app, in an INI file. Each repository keeps
// its own items, such as the bin expiry, in the registry.
class AppConfiguration : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("main.cpp makes the configuration")
  Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")
  Q_PROPERTY(ListLayout listLayout READ listLayout WRITE setListLayout NOTIFY
                 listLayoutChanged FINAL)
  Q_PROPERTY(
      RowText rowText READ rowText WRITE setRowText NOTIFY rowTextChanged FINAL)
  Q_PROPERTY(bool previewShown READ previewShown WRITE setPreviewShown NOTIFY
                 previewChanged FINAL)
  Q_PROPERTY(int previewLines READ previewLines WRITE setPreviewLines NOTIFY
                 previewChanged FINAL)
  Q_PROPERTY(int maxPreviewLines READ maxPreviewLines CONSTANT FINAL)
  Q_PROPERTY(
      SortKey sortKey READ sortKey WRITE setSortKey NOTIFY sortChanged FINAL)
  Q_PROPERTY(bool sortDescending READ sortDescending WRITE setSortDescending
                 NOTIFY sortChanged FINAL)
  Q_PROPERTY(bool showsOtherFiles READ showsOtherFiles WRITE setShowsOtherFiles
                 NOTIFY showsOtherFilesChanged FINAL)
  Q_PROPERTY(QStringList attributeKeys READ attributeKeys WRITE setAttributeKeys
                 NOTIFY attributeKeysChanged FINAL)
  Q_PROPERTY(bool inlineMath READ inlineMath WRITE setInlineMath NOTIFY
                 inlineMathChanged FINAL)
  Q_PROPERTY(bool opensInEditMode READ opensInEditMode WRITE setOpensInEditMode
                 NOTIFY editorChanged FINAL)
  Q_PROPERTY(
      bool autoSave READ autoSave WRITE setAutoSave NOTIFY editorChanged FINAL)
  Q_PROPERTY(int autoSavePause READ autoSavePause WRITE setAutoSavePause NOTIFY
                 editorChanged FINAL)
  Q_PROPERTY(FirstCursor firstCursor READ firstCursor WRITE setFirstCursor
                 NOTIFY editorChanged FINAL)
  Q_PROPERTY(
      bool lineWrap READ lineWrap WRITE setLineWrap NOTIFY editorChanged FINAL)
  Q_PROPERTY(
      bool coloring READ coloring WRITE setColoring NOTIFY editorChanged FINAL)
  Q_PROPERTY(
      bool triggers READ triggers WRITE setTriggers NOTIFY editorChanged FINAL)
  Q_PROPERTY(LinkStyle linkStyle READ linkStyle WRITE setLinkStyle NOTIFY
                 editorChanged FINAL)
  Q_PROPERTY(bool linksFromRoot READ linksFromRoot WRITE setLinksFromRoot NOTIFY
                 editorChanged FINAL)

public:
  enum class ListLayout { Compact, Normal };
  Q_ENUM(ListLayout)
  // NAV-06: what the first line of a row shows.
  enum class RowText { Title, FileName, TitleAndFileName };
  Q_ENUM(RowText)
  // NAV-11
  enum class SortKey { Title, Modified, Created, Words, FileName, OpenCount };
  Q_ENUM(SortKey)
  // EDIT-01: where the cursor stands when edit mode opens a note. With None,
  // the editor takes no focus.
  enum class FirstCursor { Start, End, LastEdit, None };
  Q_ENUM(FirstCursor)
  // LINK-12: the format of the note links that edit mode inserts.
  enum class LinkStyle { WikiName, WikiNameAndTitle, Markdown };
  Q_ENUM(LinkStyle)

  // `path` is the INI file, which the first change makes.
  explicit AppConfiguration(const QString &path, QObject *parent = nullptr);

  [[nodiscard]] ListLayout listLayout() const;
  void setListLayout(ListLayout layout);
  [[nodiscard]] RowText rowText() const;
  void setRowText(RowText text);
  // NAV-07
  [[nodiscard]] bool previewShown() const;
  void setPreviewShown(bool shown);
  // From 1 to maxPreviewLines().
  [[nodiscard]] int previewLines() const;
  void setPreviewLines(int lines);
  [[nodiscard]] static int maxPreviewLines();
  [[nodiscard]] SortKey sortKey() const;
  void setSortKey(SortKey key);
  [[nodiscard]] bool sortDescending() const;
  void setSortDescending(bool descending);
  // NAV-19: the list also shows the files that are not notes.
  [[nodiscard]] bool showsOtherFiles() const;
  void setShowsOtherFiles(bool shown);

  // NAV-24: the keys of the frontmatter that the attributes section of the
  // sidebar lists, each once.
  [[nodiscard]] QStringList attributeKeys() const;
  void setAttributeKeys(const QStringList &keys);

  // VIEW-11: `$` starts a formula.
  [[nodiscard]] bool inlineMath() const;
  void setInlineMath(bool enabled);

  // NOTE-02: a note opens in edit mode, and not in view mode.
  [[nodiscard]] bool opensInEditMode() const;
  void setOpensInEditMode(bool opens);
  // EDIT-03
  [[nodiscard]] bool autoSave() const;
  void setAutoSave(bool enabled);
  // The pause in typing before an auto-save, in milliseconds.
  [[nodiscard]] int autoSavePause() const;
  void setAutoSavePause(int milliseconds);
  [[nodiscard]] FirstCursor firstCursor() const;
  void setFirstCursor(FirstCursor cursor);
  // EDIT-06
  [[nodiscard]] bool lineWrap() const;
  void setLineWrap(bool wraps);
  // EDIT-06: edit mode colors the Markdown source.
  [[nodiscard]] bool coloring() const;
  void setColoring(bool colors);
  // EDIT-15: the typed triggers open their pickers.
  [[nodiscard]] bool triggers() const;
  void setTriggers(bool enabled);
  [[nodiscard]] LinkStyle linkStyle() const;
  void setLinkStyle(LinkStyle style);
  // LINK-13
  [[nodiscard]] bool linksFromRoot() const;
  void setLinksFromRoot(bool fromRoot);
  [[nodiscard]] LinkFormat linkFormat() const;

  [[nodiscard]] DocumentOrder noteOrder() const;

  // GH-02: the account of the GitHub token. An empty login: no account.
  [[nodiscard]] GitHubAccount gitHubAccount() const;
  void setGitHubAccount(const GitHubAccount &account);

Q_SIGNALS:
  void listLayoutChanged();
  void rowTextChanged();
  void previewChanged();
  void sortChanged();
  void showsOtherFilesChanged();
  void attributeKeysChanged();
  void inlineMathChanged();
  void editorChanged();

private:
  QSettings m_settings;
  ListLayout m_listLayout;
  RowText m_rowText;
  bool m_previewShown;
  int m_previewLines;
  SortKey m_sortKey;
  bool m_sortDescending;
  bool m_showsOtherFiles;
  QStringList m_attributeKeys;
  bool m_inlineMath;
  bool m_opensInEditMode;
  bool m_autoSave;
  int m_autoSavePause;
  FirstCursor m_firstCursor;
  bool m_lineWrap;
  bool m_coloring;
  bool m_triggers;
  LinkStyle m_linkStyle;
  bool m_linksFromRoot;
};
