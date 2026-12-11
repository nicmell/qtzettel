#pragma once

#include "apppaths.h"
#include "clock.h"

#include <StorageKit/Dir.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUuid>

#include <expected>

// A note or a folder in the recycle bin.
struct BinItem {
  QUuid id;
  // The old path, relative to the root of the repository.
  QString path;
  QDateTime deleted;
};

// The recycle bin of one repository, in the folder AppPaths::trash() of the
// data folder, outside the repository and its Git tree (D14). Each item has its
// own folder there, named after its ID, and an entry in the file index.json.
class RecycleBin {
  Q_DECLARE_TR_FUNCTIONS(RecycleBin)

public:
  // BIN-02: `expiryDays` from 0 to 30, and 0 keeps the items forever.
  RecycleBin(const AppPaths &paths, QUuid repository, int expiryDays,
             Clock clock);

  [[nodiscard]] std::expected<QList<BinItem>, QString> items() const;
  // NAV-15: moves notes and folders of the repository to the bin, each with one
  // rename. Then deletes the items past the expiry.
  std::expected<void, QString> moveToBin(const QStringList &paths);
  // BIN-03: moves the item back to its old path and makes the folders that are
  // missing. When a file has the old name now, the item takes the next free
  // name. Returns its path.
  std::expected<QString, QString> restore(QUuid item);
  std::expected<void, QString> deleteForever(QUuid item);
  // Deletes the items past the expiry. The app calls it at start.
  std::expected<void, QString> deleteExpired();

private:
  [[nodiscard]] QString itemFolder(QUuid item) const;
  std::expected<void, QString> writeItems(const QList<BinItem> &items);
  std::expected<void, QString> removeExpired(const QList<BinItem> &items);

  StorageKit::Dir m_data;
  QString m_repositoryFolder;
  QString m_binFolder;
  QString m_indexPath;
  int m_expiryDays;
  Clock m_clock;
};
