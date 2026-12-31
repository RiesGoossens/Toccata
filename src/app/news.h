#pragma once
#include <QString>
#include <QVariantList>
#include <QVersionNumber>

namespace toccata {

// The versions in a list of changes (CHANGELOG.md) that are newer than `after`; all of them if that is
// null. As {version, title, lines}, with a line as {kind, text}: "heading", "point" or "text".
// The text can have **bold** words and `keys`.
QVariantList newsAfter(const QString& changes, const QVersionNumber& after);

// The app's own list of changes.
QString listOfChanges();

// Remembers in the app's folder which version was used last. Returns the news to show now: what came
// since that version, or nothing after a first install. Before 1.0 the version was not remembered;
// whoever comes from there sees only the newest one.
QVariantList newsOnStart(const QString& folder, const QString& version, const QString& changes);

} // namespace toccata
