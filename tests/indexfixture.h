#pragma once

#include "apppaths.h"
#include "clock.h"
#include "documentindex.h"
#include "filestore.h"
#include "formatregistry.h"
#include "localstate.h"
#include "noteformats.h"
#include "repository.h"
#include "testhelpers.h"

#include <QByteArrayView>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QIODevice>
#include <QList>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QUrl>
#include <QUuid>

#include <expected>
#include <utility>

// A data folder with one repository, its index and its local state.
class IndexFixture {
public:
  [[nodiscard]] bool isValid() const { return m_data.isValid(); }

  // Writes a file of the repository. A valid `modified` becomes its time.
  [[nodiscard]] bool put(const QString &path, QByteArrayView bytes,
                         const QDateTime &modified = {}) const {
    const QString file = filePath(path);
    if (!QDir().mkpath(QFileInfo(file).absolutePath()) ||
        !writeFile(file, bytes)) {
      return false;
    }
    QFile written(file);
    return !modified.isValid() ||
           (written.open(QIODevice::ReadWrite) &&
            written.setFileTime(modified, QFileDevice::FileModificationTime));
  }

  [[nodiscard]] bool remove(const QString &path) const {
    return QFile::remove(filePath(path));
  }

  [[nodiscard]] QString filePath(const QString &path) const {
    return m_data.filePath(AppPaths::repository(m_repository) + u'/' + path);
  }

  [[nodiscard]] QString indexPath() const {
    return m_data.filePath(AppPaths::index(m_repository));
  }

  [[nodiscard]] std::expected<DocumentIndex, QString>
  openIndex(TitleSource titleSource = TitleSource::Default) const {
    return openIndex(noteFormats(), titleSource);
  }

  // The index of the files of `formats`, which must outlive it.
  [[nodiscard]] std::expected<DocumentIndex, QString>
  openIndex(const FormatRegistry &formats,
            TitleSource titleSource = TitleSource::Default) const {
    RepositoryProperties properties;
    properties.titleSource = titleSource;
    return DocumentIndex::open(AppPaths(m_data.path()),
                               {.id = m_repository,
                                .title = {},
                                .hidden = false,
                                .properties = properties,
                                .sync = {}},
                               formats, [] { return thursdayMorning(); });
  }

  // The index after one scan.
  [[nodiscard]] std::expected<DocumentIndex, QString> scannedIndex() const {
    auto opened = openIndex();
    if (!opened) {
      return std::unexpected(opened.error());
    }
    DocumentIndex index = std::move(*opened);
    if (const auto scanned = index.scan(); !scanned) {
      return std::unexpected(scanned.error());
    }
    return index;
  }

  [[nodiscard]] std::expected<LocalState, QString>
  openState(Clock clock) const {
    return LocalState::open(AppPaths(m_data.path()), m_repository,
                            std::move(clock));
  }

  [[nodiscard]] FileStore store() const {
    return {QUrl::fromLocalFile(
                m_data.filePath(AppPaths::repository(m_repository))),
            noteFormats(), [] { return thursdayMorning(); }};
  }

private:
  QTemporaryDir m_data;
  QUuid m_repository = QUuid::createUuid();
};

inline QStringList pathsOf(const QList<IndexedDocument> &documents) {
  QStringList paths;
  paths.reserve(documents.size());
  for (const IndexedDocument &document : documents) {
    paths.append(document.path);
  }
  return paths;
}
