#pragma once

#include "apppaths.h"
#include "noteformats.h"
#include "repository.h"
#include "repositoryregistry.h"
#include "testhelpers.h"
#include "workspace.h"

#include <QAbstractItemModel>
#include <QByteArray>
#include <QByteArrayView>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QFuture>
#include <QIODevice>
#include <QModelIndex>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

#include <expected>

// A data folder of the app with its repositories, for the tests of the types of
// qtzettel_ui.
class AppData {
public:
  [[nodiscard]] bool isValid() const { return m_data.isValid(); }
  [[nodiscard]] QString path() const { return m_data.path(); }
  [[nodiscard]] QString configurationPath() const {
    return m_data.filePath(QStringLiteral("configuration.ini"));
  }

  // Adds a repository to the list of the data folder.
  [[nodiscard]] std::expected<Repository, QString>
  addRepository(const QString &title) const {
    auto registry = RepositoryRegistry::load(AppPaths(path()), noteFormats());
    if (!registry) {
      return std::unexpected(registry.error());
    }
    return registry->create(title);
  }

  // Writes a file of `repository`. A valid `modified` becomes its time.
  [[nodiscard]] bool put(const Repository &repository, const QString &path,
                         QByteArrayView bytes,
                         const QDateTime &modified = {}) const {
    const QString file = filePath(repository, path);
    if (!QDir().mkpath(QFileInfo(file).absolutePath()) ||
        !writeFile(file, bytes)) {
      return false;
    }
    QFile written(file);
    return !modified.isValid() ||
           (written.open(QIODevice::ReadWrite) &&
            written.setFileTime(modified, QFileDevice::FileModificationTime));
  }

  [[nodiscard]] QString filePath(const Repository &repository,
                                 const QString &path) const {
    return m_data.filePath(AppPaths::repository(repository.id) + u'/' + path);
  }

private:
  QTemporaryDir m_data;
};

// The values of `role` in the rows of `model`.
inline QStringList columnOf(const QAbstractItemModel &model, int role) {
  QStringList values;
  values.reserve(model.rowCount());
  for (int row = 0; row < model.rowCount(); ++row) {
    values.append(model.data(model.index(row, 0), role).toString());
  }
  return values;
}

// The number of the documents of the open repository with `word` in their
// text, or -1 for an error.
inline int hitsOf(Workspace &workspace, const QString &word) {
  auto found = workspace.search(
      {.text = word, .filters = {}, .folder = {}, .order = {}});
  if (!QTest::qWaitFor([&found] { return found.isFinished(); })) {
    return -1;
  }
  const auto results = found.result();
  return results ? static_cast<int>(results->size()) : -1;
}

// Writes `bytes` to the document at `path` of the open repository, as a save of
// a view does.
inline QFuture<std::expected<bool, QString>>
saveDocument(Workspace &workspace, const QString &path,
             const QByteArray &bytes) {
  return workspace.work<bool>(
      QUuid::fromString(workspace.repositoryId()),
      [path, bytes](DocumentWork &work) -> std::expected<bool, QString> {
        const auto content = work.files->read(path);
        if (!content) {
          return std::unexpected(content.error());
        }
        const auto saved = work.files->save(path, bytes, content->stamp);
        if (!saved) {
          return std::unexpected(saved.error());
        }
        work.written.append(path);
        return true;
      });
}
