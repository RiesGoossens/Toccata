#pragma once
#include "model/score.h"

#include <QDateTime>
#include <QLockFile>
#include <QStringList>
#include <memory>

namespace toccata {

// Files on disk: the user's own, recovery copies, and the list of recent ones.
class Documents {
public:
    // `folder` holds the app's own data, not the user's scores.
    explicit Documents(const QString& folder);
    ~Documents();

    // These return an error for the user, or an empty string.
    // `remarks` gets what was changed in a file of another program.
    static QString load(const QString& path, Score& score, QStringList* remarks = nullptr);
    static QString save(const QString& path, const Score& score); // the old file stays until the new one is complete
    static QString exportMusicXml(const QString& path, const Score& score);
    static bool isImport(const QString& path); // from another program
    static QString fileName(QString text);     // without characters that a file name cannot have

    // A copy of unsaved work that an earlier session left behind.
    struct Recovered {
        QString file;
        QString title;
        QString original; // the user's own file, or empty if it was never saved
        QDateTime when;
    };
    // Leaves out the copies of other windows that are still open.
    QList<Recovered> recovered() const;
    QString writeRecovery(const Score& score, const QString& original);
    void clearRecovery();
    static void discard(const Recovered& copy);

    QStringList recent() const; // newest first, without files that are gone
    void addRecent(const QString& path);

private:
    QString m_folder;
    QString m_recovery; // this session's copy, without the ending
    std::unique_ptr<QLockFile> m_lock; // says that this session is alive
};

} // namespace toccata
