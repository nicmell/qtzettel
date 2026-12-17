#pragma once

#include "apppaths.h"
#include "formatregistry.h"
#include "repository.h"

#include <StorageKit/Dir.h>

#include <QCoreApplication>
#include <QList>
#include <QString>
#include <QUuid>

#include <expected>
#include <optional>

// The list of repositories and their properties, kept in repositories.json of
// the data folder.
class RepositoryRegistry {
  Q_DECLARE_TR_FUNCTIONS(RepositoryRegistry)

public:
  // The registry of the data folder of `paths`. With no repositories.json, the
  // list is empty. The extension of new notes is one of the note format of
  // `formats`.
  static std::expected<RepositoryRegistry, QString>
  load(const AppPaths &paths, const FormatRegistry &formats);

  [[nodiscard]] const QList<Repository> &repositories() const;
  // REPO-06: the repository that the app opens at start. None: the last opened
  // note.
  [[nodiscard]] std::optional<QUuid> startRepository() const;

  // With an `id`, the repository takes the folder of that ID, which can
  // exist already, as after a clone.
  std::expected<Repository, QString> create(const QString &title,
                                            QUuid id = {});
  // REPO-02: takes the first free title of Notes, Notes 2, Notes 3.
  std::expected<Repository, QString> createAtOnce();
  // GEN-10: for an empty list, the repository Notes with an introduction note.
  std::expected<NoteLocation, QString> makeFirstRepository();
  std::expected<void, QString> rename(QUuid id, const QString &title);
  std::expected<void, QString> setHidden(QUuid id, bool hidden);
  // `order` holds each ID of the list once.
  std::expected<void, QString> reorder(const QList<QUuid> &order);
  std::expected<void, QString>
  setProperties(QUuid id, const RepositoryProperties &properties);
  // Refuses a remote URL that holds a password.
  std::expected<void, QString> setSync(QUuid id, const SyncSettings &sync);
  std::expected<void, QString>
  setStartRepository(const std::optional<QUuid> &id);
  // Removes the repository with its folder, its bin and its other data.
  std::expected<void, QString> remove(QUuid id);

private:
  RepositoryRegistry(const AppPaths &paths, const FormatRegistry &formats);

  [[nodiscard]] std::expected<qsizetype, QString> find(QUuid id) const;
  // True when a repository other than `owner` has `title`.
  [[nodiscard]] bool titleTaken(const QString &title, QUuid owner) const;
  [[nodiscard]] std::expected<QString, QString>
  checkedTitle(const QString &title, QUuid owner) const;
  std::expected<void, QString> commit(QList<Repository> repositories,
                                      std::optional<QUuid> startRepository);

  StorageKit::Dir m_data;
  const FormatRegistry *m_formats;
  QList<Repository> m_repositories;
  std::optional<QUuid> m_startRepository = std::nullopt;
};
