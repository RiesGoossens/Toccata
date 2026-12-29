#pragma once
#include "input/keysettings.h"

#include <QObject>
#include <QVariantList>

class QKeyEvent;

namespace toccata {

class Controller;

// Behind the key settings and the cheat sheet: shows, changes, saves and prints the user's keys.
class KeyScreen : public QObject {
    Q_OBJECT
    Q_PROPERTY(int version READ version NOTIFY changed) // goes up when keys change
    Q_PROPERTY(QStringList presets READ presets CONSTANT)
    Q_PROPERTY(int preset READ preset NOTIFY changed)
    Q_PROPERTY(bool hasChanges READ hasChanges NOTIFY changed)
    // While waiting for the user to press new keys:
    Q_PROPERTY(bool capturing READ capturing NOTIFY captureChanged)
    Q_PROPERTY(QString captureTitle READ captureTitle NOTIFY captureChanged)
    Q_PROPERTY(QString captureKeys READ captureKeys NOTIFY captureChanged)
    Q_PROPERTY(QString captureMessage READ captureMessage NOTIFY captureChanged)
    Q_PROPERTY(bool canSave READ canSave NOTIFY captureChanged)

public:
    KeyScreen(Controller& app, const QString& folder);

    const KeySettings& settings() const { return m_settings; }

    int version() const { return m_version; }
    QStringList presets() const;
    int preset() const;
    bool hasChanges() const { return m_settings.hasChanges(); }
    bool capturing() const { return m_action >= 0; }
    QString captureTitle() const;
    QString captureKeys() const;
    QString captureMessage() const { return m_message; }
    bool canSave() const { return m_canSave; }

    // Actions whose name or keys match, as {id, section, title, keys: [{keys, text, fixed}], changed}.
    Q_INVOKABLE QVariantList rows(const QString& filter) const;
    // The same for the cheat sheet, spread over columns. Lines are {title, keys}, or {section}.
    Q_INVOKABLE QVariantList columns(const QString& filter, int count) const;

    // Waits for new keys, which replace `instead` or are added if it is empty.
    Q_INVOKABLE void change(int action, const QString& instead);
    void capture(const QKeyEvent& event);
    Q_INVOKABLE void saveCapture();
    Q_INVOKABLE void cancelCapture();

    Q_INVOKABLE void remove(int action, const QString& keys);
    Q_INVOKABLE void reset(int action);
    Q_INVOKABLE void resetAll();
    Q_INVOKABLE void choosePreset(int index);
    Q_INVOKABLE void importKeys();
    Q_INVOKABLE void exportKeys();
    Q_INVOKABLE void printSheet(); // as a PDF file

Q_SIGNALS:
    void changed();
    void captureChanged();

private:
    void load();
    void keysChanged(const QString& message);
    void startOver(const QString& question, const QString& button, const std::string& preset);
    QString writeSheet(const QString& path) const;

    Controller& m_app;
    QString m_file;
    KeySettings m_settings;
    bool m_unreadable = false; // the settings file; it is kept under another name
    int m_version = 0;

    int m_action = -1; // the action that waits for new keys
    std::string m_instead;
    std::string m_keys;
    bool m_more = false; // the next key continues the sequence
    QString m_message;
    bool m_canSave = false;
};

} // namespace toccata
