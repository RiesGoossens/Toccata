#include "app/news.h"

#include <QFile>
#include <QSettings>
#include <QVariantMap>

namespace toccata {

QVariantList newsAfter(const QString& changes, const QVersionNumber& after)
{
    QVariantList out;
    QVariantMap version;
    QVariantList lines;
    const auto finish = [&] {
        if (version.isEmpty())
            return;
        version[QStringLiteral("lines")] = lines;
        out.append(version);
        version.clear();
        lines.clear();
    };
    for (const QString& raw : changes.split(u'\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1String("## "))) {
            finish();
            const QString name = line.mid(3);
            const qsizetype colon = name.indexOf(u':');
            const QString number = name.left(colon < 0 ? name.size() : colon).trimmed();
            if (!after.isNull() && QVersionNumber::fromString(number) <= after)
                break; // the newest comes first
            version = {{QStringLiteral("version"), number}, {QStringLiteral("title"), colon < 0 ? QString() : name.mid(colon + 1).trimmed()}};
        } else if (!version.isEmpty() && !line.isEmpty()) {
            const bool point = line.startsWith(QLatin1String("- "));
            const bool heading = !point && line.size() > 4 && line.startsWith(QLatin1String("**")) && line.indexOf(QLatin1String("**"), 2) == line.size() - 2;
            lines.append(QVariantMap{{QStringLiteral("kind"), point ? QStringLiteral("point") : heading ? QStringLiteral("heading") : QStringLiteral("text")},
                                     {QStringLiteral("text"), point ? line.mid(2) : heading ? line.mid(2, line.size() - 4) : line}});
        }
    }
    finish();
    return out;
}

QString listOfChanges()
{
    QFile file(QStringLiteral(":/CHANGELOG.md"));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

QVariantList newsOnStart(const QString& folder, const QString& version, const QString& changes)
{
    const QString file = folder + QStringLiteral("/settings.ini");
    // What the app writes sooner or later when it is used.
    const bool used = QFile::exists(file) || QFile::exists(folder + QStringLiteral("/recent.ini")) || QFile::exists(folder + QStringLiteral("/keys.json"));
    QSettings settings(file, QSettings::IniFormat);
    const QString key = QStringLiteral("version");
    const QString before = settings.value(key).toString();
    if (before == version)
        return {};
    settings.setValue(key, version);
    if (!used)
        return {};
    if (before.isEmpty())
        return newsAfter(changes, {}).mid(0, 1);
    return newsAfter(changes, QVersionNumber::fromString(before));
}

} // namespace toccata
