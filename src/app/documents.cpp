#include "app/documents.h"

#include "files/musicxml.h"

#include <QCoreApplication>
#include <QDir>
#include <QSaveFile>
#include <QSettings>
#include <QUuid>

namespace toccata {
namespace {

constexpr qint64 largestFile = 200 * 1024 * 1024;
constexpr int recentCount = 9;

QString tr(const char* text) { return QCoreApplication::translate("Documents", text); }

QString recoveryFolder(const QString& folder) { return folder + QStringLiteral("/recovery"); }

QString settingsFile(const QString& folder) { return folder + QStringLiteral("/recent.ini"); }

// The old file stays until the new one is complete.
QString write(const QString& path, const std::string& text)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(text.data(), qint64(text.size())) != qint64(text.size())
        || !file.commit())
        return tr("%1 could not be written: %2").arg(QDir::toNativeSeparators(path), file.errorString());
    return {};
}

} // namespace

Documents::Documents(const QString& folder) : m_folder(folder)
{
    QDir().mkpath(recoveryFolder(folder));
}

Documents::Copy::Copy(const QString& folder)
    : m_file(folder + u'/' + QUuid::createUuid().toString(QUuid::WithoutBraces))
    , m_lock(std::make_unique<QLockFile>(m_file + QStringLiteral(".lock")))
{
    m_lock->setStaleLockTime(0); // however long it runs, this session is alive until its process ends
    m_lock->tryLock();
}

std::unique_ptr<Documents::Copy> Documents::newCopy() const { return std::make_unique<Copy>(recoveryFolder(m_folder)); }

QString Documents::load(const QString& path, Score& score, QStringList* remarks)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return tr("%1 could not be opened: %2").arg(QDir::toNativeSeparators(path), file.errorString());
    if (file.size() > largestFile)
        return tr("%1 is too large to be a score.").arg(QFileInfo(path).fileName());
    const QByteArray data = file.readAll();
    if (file.error() != QFileDevice::NoError)
        return tr("%1 could not be read: %2").arg(QDir::toNativeSeparators(path), file.errorString());
    const std::string_view content(data.constData(), size_t(data.size()));
    try {
        if (isImport(path)) {
            Imported in = readMusicXml(content);
            score = std::move(in.score);
            for (const std::string& problem : in.problems) {
                if (remarks)
                    remarks->append(QString::fromStdString(problem));
            }
        } else {
            score = readScore(content);
        }
    } catch (const FileError& e) {
        return tr("%1 could not be opened. %2").arg(QFileInfo(path).fileName(), QString::fromStdString(e.what()));
    }
    return {};
}

QString Documents::save(const QString& path, const Score& score)
{
    const QString error = write(path, writeScore(score));
    return error.isEmpty() ? QString() : tr("Not saved. %1").arg(error);
}

QString Documents::exportMusicXml(const QString& path, const Score& score) { return write(path, writeMusicXml(score)); }

bool Documents::isImport(const QString& path)
{
    const QString ending = QFileInfo(path).suffix().toLower();
    return ending == QLatin1String("musicxml") || ending == QLatin1String("xml") || ending == QLatin1String("mxl");
}

QString Documents::fileName(QString text)
{
    for (QChar& c : text) {
        if (QStringLiteral("<>:\"/\\|?*").contains(c) || c < u' ')
            c = u'_';
    }
    return text;
}

QList<Documents::Recovered> Documents::recovered() const
{
    QList<Recovered> out;
    const QDir folder(recoveryFolder(m_folder));
    // Tidies up after sessions that ended without anything to recover.
    for (const QFileInfo& info : folder.entryInfoList({QStringLiteral("*.lock")}, QDir::Files)) {
        const QString copy = info.path() + u'/' + info.completeBaseName();
        if (!QFile::exists(copy + QStringLiteral(".toccata"))) {
            QLockFile lock(info.filePath());
            lock.setStaleLockTime(0);
            if (lock.tryLock())
                lock.unlock();
        }
    }
    for (const QFileInfo& info : folder.entryInfoList({QStringLiteral("*.toccata")}, QDir::Files, QDir::Time)) {
        const QString copy = info.path() + u'/' + info.completeBaseName();
        QLockFile lock(copy + QStringLiteral(".lock"));
        lock.setStaleLockTime(0);
        if (!lock.tryLock())
            continue;
        QFile original(copy + QStringLiteral(".path"));
        Recovered item{info.filePath(), {}, {}, info.lastModified()};
        if (original.open(QIODevice::ReadOnly))
            item.original = QString::fromUtf8(original.readAll());
        Score score;
        if (load(info.filePath(), score).isEmpty())
            item.title = QString::fromStdString(score.title);
        if (item.title.isEmpty())
            item.title = item.original.isEmpty() ? tr("Untitled") : QFileInfo(item.original).completeBaseName();
        out.append(item);
    }
    return out;
}

QString Documents::Copy::write(const Score& score, const QString& original)
{
    const QString pathFile = m_file + QStringLiteral(".path");
    if (original.isEmpty()) {
        QFile::remove(pathFile);
    } else {
        QSaveFile file(pathFile);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(original.toUtf8());
            file.commit();
        }
    }
    return save(m_file + QStringLiteral(".toccata"), score);
}

void Documents::Copy::clear()
{
    QFile::remove(m_file + QStringLiteral(".toccata"));
    QFile::remove(m_file + QStringLiteral(".path"));
}

void Documents::discard(const Recovered& copy)
{
    QFile::remove(copy.file);
    QFile::remove(copy.file.chopped(int(sizeof("toccata")) - 1) + QStringLiteral("path"));
}

QStringList Documents::recent() const
{
    QStringList files = QSettings(settingsFile(m_folder), QSettings::IniFormat).value(QStringLiteral("files")).toStringList();
    files.removeIf([](const QString& path) { return !QFile::exists(path); });
    return files;
}

void Documents::addRecent(const QString& path)
{
    const QString file = QFileInfo(path).absoluteFilePath();
    QStringList files = recent();
    files.removeAll(file);
    files.prepend(file);
    QSettings(settingsFile(m_folder), QSettings::IniFormat).setValue(QStringLiteral("files"), files.mid(0, recentCount));
}

} // namespace toccata
