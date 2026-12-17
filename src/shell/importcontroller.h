#pragma once

#include "appconfiguration.h"
#include "formatviews.h"
#include "importer.h"
#include "workspace.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QUuid>
#include <QtQmlIntegration/qqmlintegration.h>

#include <atomic>
#include <memory>

// IMP-01 to IMP-05: copies files of the user into a folder of the open
// repository, one file at a time.
class ImportController : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(Workspace *workspace READ workspace WRITE setWorkspace NOTIFY
                 workspaceChanged REQUIRED FINAL)
  Q_PROPERTY(AppConfiguration *configuration READ configuration WRITE
                 setConfiguration NOTIFY configurationChanged REQUIRED FINAL)
  Q_PROPERTY(FormatViews *formats READ formats WRITE setFormats NOTIFY
                 formatsChanged REQUIRED FINAL)
  // From the start of an import to the end of its last copy.
  Q_PROPERTY(bool running READ running NOTIFY runningChanged FINAL)
  // The name of the file that the import copies, or an empty text.
  Q_PROPERTY(QString current READ current NOTIFY progressChanged FINAL)
  // The number of the file that the import copies, from 1.
  Q_PROPERTY(int currentNumber READ currentNumber NOTIFY progressChanged FINAL)
  Q_PROPERTY(int fileCount READ fileCount NOTIFY progressChanged FINAL)
  // IMP-04: the names of the files over 100 MiB while the question about them
  // waits for an answer.
  Q_PROPERTY(
      QStringList largeFiles READ largeFiles NOTIFY largeFilesChanged FINAL)

public:
  // IMP-04: GitHub refuses a larger file.
  static constexpr qint64 largeFileSize = qint64{100} * 1024 * 1024;

  explicit ImportController(QObject *parent = nullptr);
  ~ImportController() override;
  Q_DISABLE_COPY_MOVE(ImportController)

  [[nodiscard]] Workspace *workspace() const;
  void setWorkspace(Workspace *workspace);
  [[nodiscard]] AppConfiguration *configuration() const;
  void setConfiguration(AppConfiguration *configuration);
  [[nodiscard]] FormatViews *formats() const;
  void setFormats(FormatViews *formats);
  [[nodiscard]] bool running() const;
  [[nodiscard]] QString current() const;
  [[nodiscard]] int currentNumber() const;
  [[nodiscard]] int fileCount() const;
  [[nodiscard]] QStringList largeFiles() const;

  // IMP-01: asks for files, and imports them into the open folder.
  Q_INVOKABLE void pickFiles();
  // IMP-02: imports `urls` into `folder` of the open repository. A file that
  // is in `folder` already stays as it is.
  Q_INVOKABLE void importUrls(const QList<QUrl> &urls, const QString &folder);
  // IMP-04: the answer to the question about the large files. Without them,
  // the import goes on with the other files.
  Q_INVOKABLE void importLargeFiles(bool imported);
  // Stops the import after the part of the file that it copies. The files
  // that it imported stay.
  Q_INVOKABLE void cancel();

Q_SIGNALS:
  void workspaceChanged();
  void configurationChanged();
  void formatsChanged();
  void runningChanged();
  void progressChanged();
  void largeFilesChanged();
  // IMP-04: the import waits for the answer about `largeFiles`.
  void largeFilesAsked();
  void failed(const QString &message);
  void notified(const QString &message);

private:
  // A file of an import.
  struct Source {
    QUrl url;
    QString name;
    // 0 when the source does not know its size.
    qint64 size = 0;
    // IMP-04: the user allowed it over the limit.
    bool large = false;
  };

  // The sources of `urls` that are not in the folder at `target` yet.
  static QList<Source> sourcesOf(const QList<QUrl> &urls,
                                 const QString &target);

  void start(const QList<QUrl> &urls, const QString &folder, bool granted);
  void enqueue(const QList<Source> &sources);
  void ask(const QStringList &names);
  void copyNext();
  void place(const ImportedCopy &copy);
  void finish();
  // The notice of the end, and the open of the one imported file if `opens`.
  void announce(bool opens);
  void followRepository();

  QPointer<Workspace> m_workspace;
  QPointer<AppConfiguration> m_configuration;
  QPointer<FormatViews> m_formats;
  // Set for the import that runs, and new for each import.
  std::shared_ptr<std::atomic_bool> m_cancel;
  QUuid m_repository;
  QUrl m_root;
  QString m_folder;
  // The URLs of the file dialog, whose grants go at the end.
  QList<QUrl> m_granted;
  QList<Source> m_queue;
  QStringList m_largeFiles;
  QStringList m_imported;
  QStringList m_errors;
  QString m_current;
  int m_currentNumber = 0;
  int m_fileCount = 0;
  bool m_running = false;
};
