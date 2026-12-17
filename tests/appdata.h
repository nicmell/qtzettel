#pragma once

#include "apppaths.h"
#include "noteformats.h"
#include "repository.h"
#include "repositoryregistry.h"
#include "testhelpers.h"

#include <QAbstractItemModel>
#include <QByteArrayView>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QIODevice>
#include <QModelIndex>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>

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
