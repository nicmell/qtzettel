#include "repositoryregistry.h"

#include "fileoperations.h"
#include "remoteurl.h"
#include "textkey.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QJsonValueConstRef>

#include <algorithm>
#include <array>
#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

constexpr QStringView welcomeName = u"Welcome.md";

constexpr std::array titleSourceNames{
    std::pair{TitleSource::Default, QStringView(u"default")},
    std::pair{TitleSource::Frontmatter, QStringView(u"frontmatter")},
    std::pair{TitleSource::FirstHeading, QStringView(u"firstHeading")},
    std::pair{TitleSource::FileName, QStringView(u"fileName")},
    std::pair{TitleSource::FirstLine, QStringView(u"firstLine")},
};

QString titleSourceName(TitleSource source) {
  const auto *const found = std::ranges::find(
      titleSourceNames, source, &decltype(titleSourceNames)::value_type::first);
  return found == titleSourceNames.end() ? QString() : found->second.toString();
}

TitleSource titleSourceFromName(QStringView name) {
  const auto *const found = std::ranges::find(
      titleSourceNames, name, &decltype(titleSourceNames)::value_type::second);
  return found == titleSourceNames.end() ? TitleSource::Default : found->first;
}

QString idText(QUuid id) { return id.toString(QUuid::WithoutBraces); }

constexpr std::array credentialNames{
    std::pair{CredentialKind::None, QStringView(u"none")},
    std::pair{CredentialKind::Password, QStringView(u"password")},
    std::pair{CredentialKind::GitHub, QStringView(u"github")},
    std::pair{CredentialKind::Ssh, QStringView(u"ssh")},
};

QString credentialName(CredentialKind kind) {
  const auto *const found = std::ranges::find(
      credentialNames, kind, &decltype(credentialNames)::value_type::first);
  return found == credentialNames.end() ? u"none"_s : found->second.toString();
}

CredentialKind credentialFromName(QStringView name) {
  const auto *const found = std::ranges::find(
      credentialNames, name, &decltype(credentialNames)::value_type::second);
  return found == credentialNames.end() ? CredentialKind::None : found->first;
}

bool isSyncInterval(int minutes) {
  return std::ranges::find(syncIntervals, minutes) != syncIntervals.end();
}

QJsonObject toJson(const SyncSettings &sync) {
  return {
      {u"remoteUrl"_s, sync.remoteUrl},
      {u"branch"_s, sync.branch},
      {u"userName"_s, sync.userName},
      {u"credential"_s, credentialName(sync.credential)},
      {u"sshKey"_s, sync.sshKey.isNull() ? QString() : idText(sync.sshKey)},
      {u"committerName"_s, sync.committerName},
      {u"committerEmail"_s, sync.committerEmail},
      {u"commitMessage"_s, sync.commitMessage},
      {u"triggers"_s,
       QJsonObject{
           {u"schedule"_s, sync.triggers.schedule},
           {u"appStart"_s, sync.triggers.appStart},
           {u"save"_s, sync.triggers.save},
           {u"refresh"_s, sync.triggers.refresh},
       }},
      {u"intervalMinutes"_s, sync.intervalMinutes},
  };
}

SyncSettings syncFromJson(const QJsonObject &object) {
  const SyncSettings defaults;
  const QJsonObject triggers = object.value(u"triggers"_s).toObject();
  const int interval =
      object.value(u"intervalMinutes"_s).toInt(defaults.intervalMinutes);
  return {
      .remoteUrl = object.value(u"remoteUrl"_s).toString(),
      .branch = object.value(u"branch"_s).toString(),
      .userName = object.value(u"userName"_s).toString(),
      .credential =
          credentialFromName(object.value(u"credential"_s).toString()),
      .sshKey = QUuid::fromString(object.value(u"sshKey"_s).toString()),
      .committerName = object.value(u"committerName"_s).toString(),
      .committerEmail = object.value(u"committerEmail"_s).toString(),
      .commitMessage =
          object.value(u"commitMessage"_s).toString(defaults.commitMessage),
      .triggers =
          {
              .schedule = triggers.value(u"schedule"_s).toBool(),
              .appStart = triggers.value(u"appStart"_s).toBool(),
              .save = triggers.value(u"save"_s).toBool(),
              .refresh = triggers.value(u"refresh"_s).toBool(),
          },
      .intervalMinutes =
          isSyncInterval(interval) ? interval : defaults.intervalMinutes,
  };
}

QJsonObject toJson(const Repository &repository) {
  const RepositoryProperties &properties = repository.properties;
  return {
      {u"id"_s, idText(repository.id)},
      {u"title"_s, repository.title},
      {u"hidden"_s, repository.hidden},
      {u"icon"_s, properties.icon},
      {u"defaultText"_s, properties.defaultText},
      {u"dateFormat"_s, properties.dateFormat},
      {u"extension"_s, properties.extension},
      {u"titleSource"_s, titleSourceName(properties.titleSource)},
      {u"binExpiryDays"_s, properties.binExpiryDays},
      {u"sync"_s, toJson(repository.sync)},
  };
}

bool isBinExpiry(int days) { return days >= 0 && days <= maxBinExpiryDays; }

// REPO-07
bool isNoteExtension(const FormatRegistry &formats, const QString &extension) {
  const DocumentFormat *notes = formats.noteFormat();
  return notes != nullptr &&
         notes->extensions().contains(extension, Qt::CaseInsensitive);
}

std::optional<Repository> fromJson(const QJsonObject &object,
                                   const FormatRegistry &formats) {
  const QUuid id = QUuid::fromString(object.value(u"id"_s).toString());
  if (id.isNull()) {
    return std::nullopt;
  }
  const RepositoryProperties defaults;
  const int expiry =
      object.value(u"binExpiryDays"_s).toInt(defaults.binExpiryDays);
  const QString extension = object.value(u"extension"_s).toString();
  return Repository{
      .id = id,
      .title = object.value(u"title"_s).toString(),
      .hidden = object.value(u"hidden"_s).toBool(),
      .properties =
          {
              .icon = object.value(u"icon"_s).toString(),
              .defaultText =
                  object.value(u"defaultText"_s).toString(defaults.defaultText),
              .dateFormat = object.value(u"dateFormat"_s).toString(),
              .extension = isNoteExtension(formats, extension)
                               ? extension
                               : defaults.extension,
              .titleSource = titleSourceFromName(
                  object.value(u"titleSource"_s).toString()),
              .binExpiryDays =
                  isBinExpiry(expiry) ? expiry : defaults.binExpiryDays,
          },
      .sync = syncFromJson(object.value(u"sync"_s).toObject()),
  };
}

// The repositories of `list`, each with an ID of its own.
std::expected<QList<Repository>, QString>
repositoriesFrom(const QJsonValue &list, const FormatRegistry &formats) {
  if (!list.isArray()) {
    return std::unexpected(
        RepositoryRegistry::tr("%1 holds no list of repositories")
            .arg(AppPaths::repositoryList()));
  }
  const QJsonArray entries = list.toArray();
  QList<Repository> repositories;
  repositories.reserve(entries.size());
  for (const QJsonValueConstRef value : entries) {
    std::optional<Repository> repository = fromJson(value.toObject(), formats);
    if (!repository) {
      return std::unexpected(
          RepositoryRegistry::tr("%1 holds a repository with no valid ID")
              .arg(AppPaths::repositoryList()));
    }
    if (std::ranges::find(repositories, repository->id, &Repository::id) !=
        repositories.cend()) {
      return std::unexpected(
          RepositoryRegistry::tr("%1 holds the ID %2 two times")
              .arg(AppPaths::repositoryList(), idText(repository->id)));
    }
    repositories.append(*std::move(repository));
  }
  return repositories;
}

QString welcomeText() {
  return RepositoryRegistry::tr(
      "# Welcome\n"
      "\n"
      "QtZettel keeps each note as a plain text file in a repository. Other "
      "apps can read and change the same files.\n"
      "\n"
      "Write in this note, or add a note to this repository.\n");
}

} // namespace

RepositoryRegistry::RepositoryRegistry(const AppPaths &paths,
                                       const FormatRegistry &formats)
    : m_data(paths.baseUrl()), m_formats(&formats) {}

std::expected<RepositoryRegistry, QString>
RepositoryRegistry::load(const AppPaths &paths, const FormatRegistry &formats) {
  RepositoryRegistry registry(paths, formats);
  if (!registry.m_data.exists()) {
    return std::unexpected(tr("The data folder %1 does not exist")
                               .arg(paths.baseUrl().toLocalFile()));
  }
  if (!registry.m_data.exists(AppPaths::repositoryList())) {
    return registry;
  }
  const auto bytes = readFile(registry.m_data, AppPaths::repositoryList());
  if (!bytes) {
    return std::unexpected(bytes.error());
  }
  QJsonParseError parseError{};
  const QJsonDocument document = QJsonDocument::fromJson(*bytes, &parseError);
  if (parseError.error != QJsonParseError::NoError) {
    return std::unexpected(
        tr("%1 is not valid JSON: %2")
            .arg(AppPaths::repositoryList(), parseError.errorString()));
  }
  const QJsonObject root = document.object();
  auto repositories = repositoriesFrom(
      document.isObject() ? root.value(u"repositories"_s) : QJsonValue(),
      formats);
  if (!repositories) {
    return std::unexpected(repositories.error());
  }
  registry.m_repositories = *std::move(repositories);
  if (root.contains(u"startRepository"_s)) {
    const QUuid start =
        QUuid::fromString(root.value(u"startRepository"_s).toString());
    if (!registry.find(start)) {
      return std::unexpected(
          tr("%1 names a start repository that is not in the list")
              .arg(AppPaths::repositoryList()));
    }
    registry.m_startRepository = start;
  }
  return registry;
}

const QList<Repository> &RepositoryRegistry::repositories() const {
  return m_repositories;
}

std::optional<QUuid> RepositoryRegistry::startRepository() const {
  return m_startRepository;
}

std::expected<Repository, QString>
RepositoryRegistry::create(const QString &title, QUuid id) {
  const auto checked = checkedTitle(title, QUuid());
  if (!checked) {
    return std::unexpected(checked.error());
  }
  Repository repository{.id = id.isNull() ? QUuid::createUuid() : id,
                        .title = *checked,
                        .hidden = false,
                        .properties = {},
                        .sync = {}};
  const QString folder = AppPaths::repository(repository.id);
  if (const auto made = makeFolders(m_data, folder); !made) {
    return std::unexpected(made.error());
  }
  QList<Repository> repositories = m_repositories;
  repositories.append(repository);
  if (const auto committed = commit(std::move(repositories), m_startRepository);
      !committed) {
    // Best effort: no list names the empty folder.
    std::ignore = removeTree(m_data, folder);
    return std::unexpected(committed.error());
  }
  return repository;
}

std::expected<Repository, QString> RepositoryRegistry::createAtOnce() {
  const QString base = tr("Notes");
  QString title = base;
  for (int number = 2; titleTaken(title, QUuid()); ++number) {
    title = base + u' ' + QString::number(number);
  }
  return create(title);
}

std::expected<NoteLocation, QString> RepositoryRegistry::makeFirstRepository() {
  if (!m_repositories.isEmpty()) {
    return std::unexpected(tr("The list of repositories is not empty"));
  }
  const auto repository = createAtOnce();
  if (!repository) {
    return std::unexpected(repository.error());
  }
  NoteLocation note{.repository = repository->id,
                    .path = welcomeName.toString()};
  const auto written = safeWrite(
      m_data, AppPaths::repository(note.repository) + u'/' + note.path,
      welcomeText().toUtf8());
  if (!written) {
    // Best effort: the next start makes the first repository again.
    std::ignore = remove(note.repository);
    return std::unexpected(written.error());
  }
  return note;
}

std::expected<void, QString> RepositoryRegistry::rename(QUuid id,
                                                        const QString &title) {
  const auto index = find(id);
  if (!index) {
    return std::unexpected(index.error());
  }
  const auto checked = checkedTitle(title, id);
  if (!checked) {
    return std::unexpected(checked.error());
  }
  QList<Repository> repositories = m_repositories;
  repositories[*index].title = *checked;
  return commit(std::move(repositories), m_startRepository);
}

std::expected<void, QString> RepositoryRegistry::setHidden(QUuid id,
                                                           bool hidden) {
  const auto index = find(id);
  if (!index) {
    return std::unexpected(index.error());
  }
  QList<Repository> repositories = m_repositories;
  repositories[*index].hidden = hidden;
  return commit(std::move(repositories), m_startRepository);
}

std::expected<void, QString>
RepositoryRegistry::reorder(const QList<QUuid> &order) {
  const bool permutation =
      order.size() == m_repositories.size() &&
      std::ranges::all_of(m_repositories, [&order](const Repository &item) {
        return order.contains(item.id);
      });
  if (!permutation) {
    return std::unexpected(
        tr("The new order must hold each repository of the list once"));
  }
  QList<Repository> repositories;
  repositories.reserve(order.size());
  for (const QUuid id : order) {
    const auto found = std::ranges::find(m_repositories, id, &Repository::id);
    if (found == m_repositories.cend()) {
      return std::unexpected(tr("No repository has the ID %1").arg(idText(id)));
    }
    repositories.append(*found);
  }
  return commit(std::move(repositories), m_startRepository);
}

std::expected<void, QString>
RepositoryRegistry::setProperties(QUuid id,
                                  const RepositoryProperties &properties) {
  const auto index = find(id);
  if (!index) {
    return std::unexpected(index.error());
  }
  if (!isNoteExtension(*m_formats, properties.extension)) {
    return std::unexpected(
        tr("\"%1\" is not an extension of notes, such as md or txt")
            .arg(properties.extension));
  }
  if (!isBinExpiry(properties.binExpiryDays)) {
    return std::unexpected(tr("The bin keeps items for 0 to %1 days, not %2")
                               .arg(QString::number(maxBinExpiryDays),
                                    QString::number(properties.binExpiryDays)));
  }
  QList<Repository> repositories = m_repositories;
  repositories[*index].properties = properties;
  return commit(std::move(repositories), m_startRepository);
}

std::expected<void, QString>
RepositoryRegistry::setSync(QUuid id, const SyncSettings &sync) {
  const auto index = find(id);
  if (!index) {
    return std::unexpected(index.error());
  }
  if (!sync.remoteUrl.isEmpty()) {
    if (const auto url = RemoteUrl::parse(sync.remoteUrl); !url) {
      return std::unexpected(url.error());
    }
  }
  if (!isSyncInterval(sync.intervalMinutes)) {
    return std::unexpected(tr("%1 minutes is no interval of the schedule")
                               .arg(QString::number(sync.intervalMinutes)));
  }
  QList<Repository> repositories = m_repositories;
  repositories[*index].sync = sync;
  return commit(std::move(repositories), m_startRepository);
}

std::expected<void, QString>
RepositoryRegistry::setStartRepository(const std::optional<QUuid> &id) {
  if (id) {
    if (const auto index = find(*id); !index) {
      return std::unexpected(index.error());
    }
  }
  return commit(m_repositories, id);
}

std::expected<void, QString> RepositoryRegistry::remove(QUuid id) {
  const auto index = find(id);
  if (!index) {
    return std::unexpected(index.error());
  }
  for (const QString &path :
       {AppPaths::repository(id), AppPaths::trash(id), AppPaths::index(id),
        AppPaths::state(id), AppPaths::log(id), AppPaths::oldLog(id)}) {
    if (const auto removed = removeTree(m_data, path); !removed) {
      return std::unexpected(removed.error());
    }
  }
  QList<Repository> repositories = m_repositories;
  repositories.removeAt(*index);
  const std::optional<QUuid> start =
      m_startRepository == id ? std::nullopt : m_startRepository;
  return commit(std::move(repositories), start);
}

std::expected<qsizetype, QString> RepositoryRegistry::find(QUuid id) const {
  const auto found = std::ranges::find(m_repositories, id, &Repository::id);
  if (found == m_repositories.cend()) {
    return std::unexpected(tr("No repository has the ID %1").arg(idText(id)));
  }
  return found - m_repositories.cbegin();
}

bool RepositoryRegistry::titleTaken(const QString &title, QUuid owner) const {
  const QString key = comparisonKey(title);
  return std::ranges::any_of(
      m_repositories, [&key, &owner](const Repository &repository) {
        return repository.id != owner && comparisonKey(repository.title) == key;
      });
}

std::expected<QString, QString>
RepositoryRegistry::checkedTitle(const QString &title, QUuid owner) const {
  QString trimmed = title.trimmed();
  if (trimmed.isEmpty()) {
    return std::unexpected(tr("A repository needs a title"));
  }
  if (titleTaken(trimmed, owner)) {
    return std::unexpected(
        tr("A repository with the title \"%1\" exists").arg(trimmed));
  }
  return trimmed;
}

std::expected<void, QString>
RepositoryRegistry::commit(QList<Repository> repositories,
                           std::optional<QUuid> startRepository) {
  QJsonArray list;
  for (const Repository &repository : repositories) {
    list.append(toJson(repository));
  }
  QJsonObject root{{u"repositories"_s, list}};
  if (startRepository) {
    root.insert(u"startRepository"_s, idText(*startRepository));
  }
  const auto written = safeWrite(m_data, AppPaths::repositoryList(),
                                 QJsonDocument(root).toJson());
  if (!written) {
    return std::unexpected(written.error());
  }
  m_repositories = std::move(repositories);
  m_startRepository = startRepository;
  return {};
}
