#pragma once

#include <QObject>
#include <QString>
#include <QUuid>

#include <array>

inline constexpr int defaultBinExpiryDays = 7;
inline constexpr int maxBinExpiryDays = 30;

// The enums of a repository, in a namespace that the meta-object system reads.
namespace repository_enums {
Q_NAMESPACE

// Where the title of a note comes from.
enum class TitleSource {
  Default,
  Frontmatter,
  FirstHeading,
  FileName,
  FirstLine,
};
Q_ENUM_NS(TitleSource)

} // namespace repository_enums

using repository_enums::TitleSource;

// The properties of a repository that the user sets.
struct RepositoryProperties {
  QString icon;
  QString defaultText = QStringLiteral("# $title$\n\n");
  // A format of QDateTime::toString(). Empty: no date in the names of new
  // notes.
  QString dateFormat;
  QString extension = QStringLiteral("md");
  TitleSource titleSource = TitleSource::Default;
  int binExpiryDays = defaultBinExpiryDays;

  friend bool operator==(const RepositoryProperties &,
                         const RepositoryProperties &) = default;
};

// SYNC-05: the intervals of the schedule, in minutes.
inline constexpr std::array syncIntervals{5,   10,  15,  30,  60,
                                          180, 360, 720, 1440};
inline constexpr int defaultSyncInterval = 30;

// The secret that the remote of a repository asks for. The secret itself is
// in the SecretStore.
enum class CredentialKind {
  None,
  // A password or a token, with the user name.
  Password,
  // GH-06: the token of the GitHub account, with its login as the user name.
  GitHub,
  // GIT-06: the SSH key SyncSettings::sshKey.
  Ssh,
};

// SYNC-03
struct SyncTriggers {
  bool schedule = false;
  bool appStart = false;
  bool save = false;
  bool refresh = false;

  friend bool operator==(const SyncTriggers &, const SyncTriggers &) = default;
};

// The Git sync of a repository.
struct SyncSettings {
  // NFR-01: empty while the user sets no remote. Then the repository does not
  // sync.
  QString remoteUrl;
  // GIT-04: empty for the default branch of the remote.
  QString branch;
  QString userName;
  CredentialKind credential = CredentialKind::None;
  // With CredentialKind::Ssh: a key of the KeyManager, or the ID of the
  // repository for a pasted key.
  QUuid sshKey;
  QString committerName;
  QString committerEmail;
  // GIT-05
  QString commitMessage = QStringLiteral("Sync $$yyyy-MM-dd HH:mm$$");
  SyncTriggers triggers;
  // One of syncIntervals.
  int intervalMinutes = defaultSyncInterval;

  friend bool operator==(const SyncSettings &, const SyncSettings &) = default;
};

struct Repository {
  QUuid id;
  QString title;
  bool hidden = false;
  RepositoryProperties properties;
  SyncSettings sync;

  friend bool operator==(const Repository &, const Repository &) = default;
};

// A note of a repository, with its path relative to the root of the repository.
struct NoteLocation {
  QUuid repository;
  QString path;
};
