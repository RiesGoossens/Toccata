#pragma once
#include "app/documents.h"
#include "input/input.h"
#include "playback/player.h"

#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <functional>

class QKeyEvent;

namespace toccata {

struct AppOptions {
    bool silent = false;       // no sound device
    bool startScreen = true;   // otherwise opens an empty score for violin and viola
    QString dataFolder;
    QString file;              // opened at once
    // Stands in for the system's file dialog in tests. Gets whether it is for saving; empty = cancelled.
    std::function<QString(bool)> chooseFile;
};

// Connects the window to the editor and to files. Holds no musical logic of its own.
class Controller : public QObject, private FileActions {
    Q_OBJECT
    Q_PROPERTY(Page page READ page NOTIFY changed)
    Q_PROPERTY(QString windowTitle READ windowTitle NOTIFY changed)
    Q_PROPERTY(bool writing READ writing NOTIFY changed)
    Q_PROPERTY(bool selecting READ selecting NOTIFY changed)
    Q_PROPERTY(QString inputText READ inputText NOTIFY changed)
    Q_PROPERTY(QString pendingText READ pendingText NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(bool messageIsError READ messageIsError NOTIFY changed)
    Q_PROPERTY(QString positionText READ positionText NOTIFY changed)
    Q_PROPERTY(QVariantList hints READ hints NOTIFY changed)
    Q_PROPERTY(bool asking READ asking NOTIFY changed)
    Q_PROPERTY(bool askingForStaff READ askingForStaff NOTIFY changed)
    Q_PROPERTY(QString question READ question NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(QVariantMap choice READ choice NOTIFY changed)
    Q_PROPERTY(QVariantList startItems READ startItems NOTIFY startItemsChanged)

public:
    enum Page { StartPage, NewScorePage, ScorePage };
    Q_ENUM(Page)

    explicit Controller(AppOptions options, QObject* parent = nullptr);

    Page page() const { return m_page; }
    QString windowTitle() const;
    bool writing() const { return m_editor.mode == Mode::Write; }
    bool selecting() const { return m_editor.anchor && m_editor.anchor->keep; }
    QString inputText() const;
    QString pendingText() const { return QString::fromStdString(m_input.pendingText()); }
    QString message() const;
    bool messageIsError() const { return m_notice.isEmpty() ? m_input.messageIsError() : m_noticeIsError; }
    QString positionText() const { return QString::fromStdString(m_editor.describePosition()); }
    QVariantList hints() const;
    bool asking() const { return m_input.prompt() != PromptKind::None; }
    bool askingForStaff() const { return m_input.prompt() == PromptKind::SendTo; }
    QString question() const;
    bool playing() const { return m_player.isPlaying(); }
    // A question with buttons, as {text, buttons: [{key, label}]}. Empty if there is none.
    QVariantMap choice() const;
    // The start screen's list, as {kind, title, detail, key}.
    QVariantList startItems() const { return m_startItems; }

    // Returns false for keys that cannot be bound, such as Shift alone.
    bool handleKey(const QKeyEvent& event);
    // Runs a command that does not come from a key.
    void perform(const std::string& command, const Args& args = {});

    Q_INVOKABLE void pressKey(const QString& name); // named as in the key map
    Q_INVOKABLE void runCommand(const QString& id) { perform(id.toStdString()); }
    Q_INVOKABLE void answer(const QString& text);
    Q_INVOKABLE void answerStaff(int staff);
    Q_INVOKABLE void cancelQuestion();
    // Instruments that match the text, as {name, staff}.
    Q_INVOKABLE QVariantList staffChoices(const QString& filter) const;

    Q_INVOKABLE void choose(int button);
    Q_INVOKABLE void activateStartItem(int index);
    Q_INVOKABLE void discardStartItem(int index);

    // Instruments for a new score that match the text, as {name, id}.
    Q_INVOKABLE QVariantList instrumentChoices(const QString& filter) const;
    // Opens a new score. Returns what is wrong as {field, message}, or nothing.
    Q_INVOKABLE QVariantMap createScore(const QVariantMap& form);
    Q_INVOKABLE void cancelNewScore();

    Q_INVOKABLE void fileChosen(const QUrl& file);
    Q_INVOKABLE void fileCancelled();
    // Whether the window may close now. If not, the user is asked first and `closeNow` may follow.
    Q_INVOKABLE bool readyToClose();

    const Editor& editor() const { return m_editor; }
    Moment playPosition() const { return m_player.position(); }
    bool hasUnsavedChanges() const;

Q_SIGNALS:
    void changed();
    void startItemsChanged();
    void fileWanted(bool saving, const QUrl& suggestion);
    void closeNow();

protected:
    void timerEvent(QTimerEvent*) override;

private:
    using Action = std::function<void()>;
    struct Choice {
        QString text;
        struct Button {
            QString key;
            QString label;
            Action action;
        };
        QList<Button> buttons;
    };

    void newScore() override;
    void open() override;
    void save() override;
    void saveAs() override;

    void update();
    void notify(const QString& message, bool isError = false);
    void ask(Choice choice);
    // Runs the action once unsaved changes are saved or given up.
    void leaveScore(const Action& next);
    void saveThen(const Action& next);
    void chooseFile(bool saving, const Action& next);
    void saveTo(const QString& path, const Action& next);
    bool openFile(const QString& path);
    void recover(const Documents::Recovered& copy);
    void showScore(Score score, const QString& path, bool isSaved);
    void autosave();
    void refreshStart();
    QString documentName() const;

    AppOptions m_options;
    Documents m_documents;
    Player m_player;
    Editor m_editor;
    CommandRegistry m_commands;
    InputEngine m_input;
    int m_timer = 0;

    Page m_page = StartPage;
    bool m_hasScore = false;
    QString m_path;               // empty until the score is saved
    std::optional<Score> m_saved; // as it is in the file; nothing for recovered work
    std::optional<Score> m_autosaved;
    QTimer m_autosaveTimer;
    QString m_notice;
    bool m_noticeIsError = false;
    std::optional<Choice> m_choice;
    bool m_dialogSaves = false;
    Action m_afterDialog;
    bool m_closing = false;
    QVariantList m_startItems;
    QList<Documents::Recovered> m_recovered;
};

} // namespace toccata
