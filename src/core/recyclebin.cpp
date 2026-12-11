#include "recyclebin.h"

#include "filenames.h"
#include "fileoperations.h"

#include <StorageKit/File.h>
#include <StorageKit/FileInfo.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QJsonValueConstRef>

#include <algorithm>
#include <optional>
#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

QString idText(QUuid id) { return id.toString(QUuid::WithoutBraces); }

QJsonObject toJson(const BinItem &item) {
  return {{u"id"_s, idText(item.id)},
          {u"path"_s, item.path},
          {u"deleted"_s, item.deleted.toUTC().toString(Qt::ISODateWithMs)}};
}

std::optional<BinItem> fromJson(const QJsonObject &object) {
  BinItem item{.id = QUuid::fromString(object.value(u"id"_s).toString()),
               .path = object.value(u"path"_s).toString(),
               .deleted = QDateTime::fromString(
                   object.value(u"deleted"_s).toString(), Qt::ISODateWithMs)};
  if (item.id.isNull() || item.path.isEmpty() || !item.deleted.isValid()) {
    return std::nullopt;
  }
  return item;
}

} // namespace

RecycleBin::RecycleBin(const AppPaths &paths, QUuid repository, int expiryDays,
                       Clock clock)
    : m_data(paths.baseUrl()),
      m_repositoryFolder(AppPaths::repository(repository)),
      m_binFolder(AppPaths::trash(repository)),
      m_indexPath(pathIn(m_binFolder, u"index.json"_s)),
      m_expiryDays(expiryDays), m_clock(std::move(clock)) {}

std::expected<QList<BinItem>, QString> RecycleBin::items() const {
  if (!m_data.exists(m_indexPath)) {
    return QList<BinItem>();
  }
  const auto bytes = readFile(m_data, m_indexPath);
  if (!bytes) {
    return std::unexpected(bytes.error());
  }
  QJsonParseError parseError{};
  const QJsonDocument document = QJsonDocument::fromJson(*bytes, &parseError);
  if (parseError.error != QJsonParseError::NoError) {
    return std::unexpected(tr("%1 is not valid JSON: %2")
                               .arg(m_indexPath, parseError.errorString()));
  }
  const QJsonValue entries = document.object().value(u"items"_s);
  if (!document.isObject() || !entries.isArray()) {
    return std::unexpected(tr("%1 holds no list of items").arg(m_indexPath));
  }
  const QJsonArray list = entries.toArray();
  QList<BinItem> items;
  items.reserve(list.size());
  for (const QJsonValueConstRef value : list) {
    std::optional<BinItem> item = fromJson(value.toObject());
    if (!item) {
      return std::unexpected(
          tr("%1 holds an item with no valid ID, path or time")
              .arg(m_indexPath));
    }
    items.append(*std::move(item));
  }
  return items;
}

std::expected<void, QString> RecycleBin::moveToBin(const QStringList &paths) {
  auto items = this->items();
  if (!items) {
    return std::unexpected(items.error());
  }
  if (const auto made = makeFolders(m_data, m_binFolder); !made) {
    return std::unexpected(made.error());
  }
  const QDateTime now = m_clock();
  QList<BinItem> added;
  added.reserve(paths.size());
  for (const QString &path : paths) {
    added.append({.id = QUuid::createUuid(), .path = path, .deleted = now});
  }
  // Each item that moves has its entry, also after a stop of the app.
  if (const auto written = writeItems(*items + added); !written) {
    return std::unexpected(written.error());
  }
  std::optional<QString> failure = std::nullopt;
  items->reserve(items->size() + added.size());
  for (const BinItem &item : std::as_const(added)) {
    const QString folder = itemFolder(item.id);
    if (m_data.mkdir(folder) &&
        m_data.rename(pathIn(m_repositoryFolder, item.path),
                      pathIn(folder, nameOf(item.path)))) {
      items->append(item);
      continue;
    }
    // Best effort: an empty folder in the bin, which no entry names.
    m_data.rmdir(folder);
    if (!failure) {
      failure = tr("Could not move %1 to the bin").arg(item.path);
    }
  }
  if (failure) {
    // Best effort: deleteForever() and the expiry clear an entry whose item
    // did not move.
    std::ignore = writeItems(*items);
    return std::unexpected(*failure);
  }
  return {};
}

std::expected<QString, QString> RecycleBin::restore(QUuid item) {
  auto items = this->items();
  if (!items) {
    return std::unexpected(items.error());
  }
  const auto found = std::ranges::find(*items, item, &BinItem::id);
  if (found == items->end()) {
    return std::unexpected(tr("The bin holds no item %1").arg(idText(item)));
  }
  const QString source = pathIn(itemFolder(item), nameOf(found->path));
  const StorageKit::FileInfo entry =
      StorageKit::File(m_data, source).fileInfo();
  if (!entry.exists()) {
    return std::unexpected(tr("The bin lost the item %1").arg(found->path));
  }
  const QString folder = parentOf(found->path);
  const QString target = folder.isEmpty() ? m_repositoryFolder
                                          : pathIn(m_repositoryFolder, folder);
  if (const auto made = makeFolders(m_data, target); !made) {
    return std::unexpected(made.error());
  }
  auto names = FileNames::inFolder(m_data, target);
  if (!names) {
    return std::unexpected(names.error());
  }
  QString path = pathIn(folder, names->takeFreeName(entry));
  if (!m_data.rename(source, pathIn(m_repositoryFolder, path))) {
    return std::unexpected(tr("Could not restore %1").arg(found->path));
  }
  // Best effort: an empty folder in the bin, which no entry names.
  m_data.rmdir(itemFolder(item));
  items->erase(found);
  if (const auto written = writeItems(*items); !written) {
    return std::unexpected(written.error());
  }
  return path;
}

std::expected<void, QString> RecycleBin::deleteForever(QUuid item) {
  auto items = this->items();
  if (!items) {
    return std::unexpected(items.error());
  }
  const auto found = std::ranges::find(*items, item, &BinItem::id);
  if (found == items->end()) {
    return std::unexpected(tr("The bin holds no item %1").arg(idText(item)));
  }
  if (const auto removed = removeTree(m_data, itemFolder(item)); !removed) {
    return std::unexpected(removed.error());
  }
  items->erase(found);
  return writeItems(*items);
}

std::expected<void, QString> RecycleBin::deleteExpired() {
  const auto items = this->items();
  if (!items) {
    return std::unexpected(items.error());
  }
  if (m_expiryDays == 0) {
    return {};
  }
  const QDateTime now = m_clock();
  QList<BinItem> kept;
  std::optional<QString> failure = std::nullopt;
  for (const BinItem &item : *items) {
    if (item.deleted.addDays(m_expiryDays) > now) {
      kept.append(item);
      continue;
    }
    if (const auto removed = removeTree(m_data, itemFolder(item.id));
        !removed) {
      kept.append(item);
      failure = removed.error();
    }
  }
  if (kept.size() != items->size()) {
    if (const auto written = writeItems(kept); !written) {
      return std::unexpected(written.error());
    }
  }
  if (failure) {
    return std::unexpected(*failure);
  }
  return {};
}

QString RecycleBin::itemFolder(QUuid item) const {
  return pathIn(m_binFolder, idText(item));
}

std::expected<void, QString>
RecycleBin::writeItems(const QList<BinItem> &items) {
  QJsonArray list;
  for (const BinItem &item : items) {
    list.append(toJson(item));
  }
  const auto written =
      safeWrite(m_data, m_indexPath,
                QJsonDocument(QJsonObject{{u"items"_s, list}}).toJson());
  if (!written) {
    return std::unexpected(written.error());
  }
  return {};
}
