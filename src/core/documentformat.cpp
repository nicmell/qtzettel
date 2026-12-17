#include "documentformat.h"

#include <QCoreApplication>

DocumentFormat::~DocumentFormat() = default;

std::expected<QByteArray, QString>
DocumentFormat::withMark(QByteArrayView /*bytes*/, Mark /*mark*/,
                         bool /*marked*/) const {
  return std::unexpected(
      QCoreApplication::translate("DocumentFormat", "Files of %1 have no marks")
          .arg(id()));
}

std::expected<NewFile, QString>
DocumentFormat::newFile(const NewFileRequest & /*request*/) const {
  return std::unexpected(
      QCoreApplication::translate("DocumentFormat", "%1 makes no new files")
          .arg(id()));
}

std::optional<MergedFile> DocumentFormat::merged(const FileVersions &) const {
  return std::nullopt;
}
