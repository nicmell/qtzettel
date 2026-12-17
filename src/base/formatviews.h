#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

#include <expected>

// A tab of the right panel.
struct FormatPanel {
  Q_GADGET
  QML_VALUE_TYPE(formatPanel)
  Q_PROPERTY(QString name MEMBER name FINAL)
  Q_PROPERTY(QString title MEMBER title FINAL)
  Q_PROPERTY(QUrl source MEMBER source FINAL)

public:
  // Q_GADGET declares member functions, so the check takes it for a class.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // The tab button has the object name `<name>Tab`.
  QString name;
  QString title;
  // A DocumentPanel.
  QUrl source;
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  friend bool operator==(const FormatPanel &, const FormatPanel &) = default;
};

// An entry of the menu "New": a format that makes new documents.
struct NewDocumentEntry {
  Q_GADGET
  QML_VALUE_TYPE(newDocumentEntry)
  Q_PROPERTY(QString formatId MEMBER formatId FINAL)
  Q_PROPERTY(QString label MEMBER label FINAL)
  Q_PROPERTY(QUrl icon MEMBER icon FINAL)

public:
  // Q_GADGET declares member functions, so the check takes it for a class.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  QString formatId;
  QString label;
  QUrl icon;
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  friend bool operator==(const NewDocumentEntry &,
                         const NewDocumentEntry &) = default;
};

// What the shell shows for a format.
struct FormatView {
  QString formatId;
  QUrl icon;
  // A DocumentView, or empty: the app of the system opens the document.
  QUrl view;
  QList<FormatPanel> panels;
  // A ConfigurationSection, or empty.
  QUrl configuration;
  // The entry of the format in the menu of new documents, or empty for none.
  QString newLabel;
};

// The views of the formats of the app. main.cpp makes it, and the formats add
// their views.
class FormatViews : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("main.cpp makes the views of the formats")
  // The configuration section of each format that has one, in the order of
  // the formats.
  Q_PROPERTY(QList<QUrl> configurations READ configurations CONSTANT FINAL)
  // The formats with a `newLabel`, in the order of the formats.
  Q_PROPERTY(
      QList<NewDocumentEntry> newDocuments READ newDocuments CONSTANT FINAL)

public:
  explicit FormatViews(QObject *parent = nullptr);

  // Refuses a view with no format ID, or a second one for a format.
  std::expected<void, QString> add(FormatView view);
  // The view of `formatId`, or a view with an empty URL for a format with
  // none.
  [[nodiscard]] FormatView viewOf(const QString &formatId) const;
  // The icon of `formatId`, or the icon of a file for a format with none and
  // for an empty ID.
  [[nodiscard]] QUrl iconOf(const QString &formatId) const;
  [[nodiscard]] QList<QUrl> configurations() const;
  [[nodiscard]] QList<NewDocumentEntry> newDocuments() const;

private:
  QList<FormatView> m_views;
};
