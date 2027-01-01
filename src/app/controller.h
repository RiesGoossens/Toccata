#pragma once
#include "app/appearance.h"
#include "app/documents.h"
#include "app/keyscreen.h"
#include "app/printscreen.h"
#include "input/input.h"
#include "playback/player.h"

#include <QObject>
#include <QPointer>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <functional>
#include <memory>
#include <vector>

class QKeyEvent;

namespace toccata {

struct AppOptions {
    bool silent = false;       // no sound device
    bool startScreen = true;   // otherwise opens an empty score for violin and viola
    QString dataFolder;
    QString file;              // opened at once
    // Stands in for the system's file dialog in tests. Gets whether it is for saving; empty = cancelled.
    std::function<QString(bool)> chooseFile;
    bool tellNews = false;     // shows what is new after an update
    bool ownTitleBar = false; // draws it on any system, for tests; on Windows it always does
    QString printToFile; // for tests, instead of paper
};

// Connects the window to the editor and to files. Holds no musical logic of its own.
class Controller : public QObject, private FileActions, private WindowActions {
    Q_OBJECT
    Q_PROPERTY(Page page READ page NOTIFY changed)
    Q_PROPERTY(QString windowTitle READ windowTitle NOTIFY changed)
    Q_PROPERTY(bool writing READ writing NOTIFY changed)
    Q_PROPERTY(bool selecting READ selecting NOTIFY changed)
    Q_PROPERTY(int selectedVoice READ selectedVoice NOTIFY changed)
    Q_PROPERTY(QString inputText READ inputText NOTIFY changed)
    Q_PROPERTY(QString pendingText READ pendingText NOTIFY changed)
    Q_PROPERTY(QString pendingTitle READ pendingTitle NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(bool messageIsError READ messageIsError NOTIFY changed)
    Q_PROPERTY(QString positionText READ positionText NOTIFY positionTextChanged)
    Q_PROPERTY(QVariantList hints READ hints NOTIFY changed)
    Q_PROPERTY(bool asking READ asking NOTIFY changed)
    Q_PROPERTY(bool askingForChoice READ askingForChoice NOTIFY changed)
    // The text is typed in the score itself, and not in a window.
    Q_PROPERTY(bool typing READ typing NOTIFY changed)
    Q_PROPERTY(QString startText READ startText NOTIFY changed)
    Q_PROPERTY(QString question READ question NOTIFY changed)
    Q_PROPERTY(Overlay overlay READ overlay NOTIFY changed)
    Q_PROPERTY(toccata::KeyScreen* keys READ keys CONSTANT)
    Q_PROPERTY(toccata::PrintScreen* printing READ printScreen CONSTANT)
    Q_PROPERTY(toccata::Appearance* view READ viewPointer CONSTANT)
    Q_PROPERTY(QVariantList keypad READ keypad NOTIFY changed)
    Q_PROPERTY(int keypadPage READ keypadPage NOTIFY changed)
    Q_PROPERTY(QString keypadKey READ keypadKey NOTIFY changed)
    Q_PROPERTY(QVariantList menus READ menus CONSTANT)
    Q_PROPERTY(bool menuOpen MEMBER m_menuOpen NOTIFY menuOpenChanged) // told by the window
    Q_PROPERTY(QVariantList zoomMenu READ zoomMenu CONSTANT)
    Q_PROPERTY(QVariantMap bar READ bar NOTIFY changed)
    Q_PROPERTY(QVariantList noteBar READ noteBar NOTIFY changed)
    Q_PROPERTY(QVariantList groupBar READ groupBar NOTIFY changed) // groups of commands behind a key, such as Markings
    Q_PROPERTY(QVariantList startKeys READ startKeys NOTIFY changed)
    Q_PROPERTY(QVariantList preferences READ preferences NOTIFY changed)
    Q_PROPERTY(QQuickWindow* front READ front WRITE setFront NOTIFY frontChanged) // told by the window
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(QVariantMap choice READ choice NOTIFY changed)
    Q_PROPERTY(QVariantList news READ news NOTIFY newsChanged)
    Q_PROPERTY(bool newsAfterUpdate READ newsAfterUpdate NOTIFY newsChanged)
    Q_PROPERTY(QVariantList tabs READ tabs NOTIFY changed)
    Q_PROPERTY(int currentTab READ currentTab NOTIFY changed)
    Q_PROPERTY(QVariantList startItems READ startItems NOTIFY startItemsChanged)

public:
    enum Page { StartPage, NewScorePage, ScorePage };
    Q_ENUM(Page)

    // What lies over the page.
    enum Overlay { NoOverlay, PaletteOverlay, KeysOverlay, CheatSheetOverlay, PrintOverlay, PreferencesOverlay, NewsOverlay };
    Q_ENUM(Overlay)

    // A question with buttons, each with a key. The first is what Enter does.
    struct Choice {
        QString text;
        struct Button {
            QString key;
            QString label;
            std::function<void()> action;
        };
        QList<Button> buttons;
    };
    // A file to ask the user for.
    struct FileWish {
        bool saving = false;
        bool folder = false; // a folder instead of a file
        QString suggestion; // a folder, or when saving a file; a name alone goes to the documents folder
        QString filter;
        QString suffix;
        std::function<void(const QString&)> then; // not called if the user cancels
    };

    explicit Controller(AppOptions options, QObject* parent = nullptr);

    Page page() const { return m_page; }
    QString windowTitle() const;
    bool writing() const { return m_editor.mode == Mode::Write; }
    bool selecting() const { return m_editor.anchor && m_editor.anchor->keep; }
    // If only one voice is selected, its number; otherwise 0.
    int selectedVoice() const;
    QString inputText() const;
    QString pendingText() const { return QString::fromStdString(m_input.pendingText()); }
    QString pendingTitle() const { return QString::fromStdString(m_input.pendingTitle()); }
    QString message() const;
    bool messageIsError() const { return m_notice.isEmpty() ? m_input.messageIsError() : m_noticeIsError; }
    QString positionText() const { return m_dragged.isEmpty() ? QString::fromStdString(m_editor.describePosition()) : m_dragged; }
    // What to say instead of the place while a marking is dragged; empty when it is not.
    void showDrag(const QString& text);
    QVariantList hints() const;
    bool asking() const { return m_input.prompt() != PromptKind::None; }
    bool typing() const { return m_input.typing(); }
    const InputEngine& input() const { return m_input; }
    // The word in the text field.
    Q_INVOKABLE QString typedWord() const { return m_input.typing() ? QString::fromStdString(m_input.typing()->word()) : QString(); }
    Q_INVOKABLE void typeText(const QString& text);
    Q_INVOKABLE bool moveTyping(int by); // to another word
    Q_INVOKABLE void typeVerse(int by);
    Q_INVOKABLE void finishTyping();
    // The score with the text that is being typed.
    Score shownScore() const { return m_input.preview(); }
    // The answer is one of choices().
    bool askingForChoice() const { return m_input.prompt() == PromptKind::SendTo || m_input.prompt() == PromptKind::Instrument; }
    // What the answer is now, to be corrected.
    QString startText() const { return QString::fromStdString(promptStart(m_editor, m_input.prompt())); }
    QString question() const;
    bool playing() const { return m_player.isPlaying(); }
    // A question with buttons, as {text, buttons: [{key, label}]}. Empty if there is none.
    QVariantMap choice() const;
    // The start screen's list, as {kind, title, detail, key}.
    QVariantList startItems() const { return m_startItems; }
    // The open scores, as {id, name, detail, unsaved}.
    QVariantList tabs() const;
    int currentTab() const { return m_current; }
    // Of the score that is shown. Every open score has its own; 0 if there is none.
    int scoreId() const { return m_open.empty() ? 0 : now().id; }
    bool isOpen(int scoreId) const { return tabOf(scoreId) >= 0; }

    Overlay overlay() const { return m_overlay; }
    // Versions and what changed in them; see newsAfter().
    QVariantList news() const { return m_news; }
    bool newsAfterUpdate() const { return m_newsAfterUpdate; }
    // Once the window is there: shows what is new if this is another version than the last time.
    void begin();
    KeyScreen* keys() { return &m_keys; }
    PrintScreen* printScreen() { return &m_print; }
    const PrintScreen& paper() const { return m_print; }
    const Appearance& view() const { return m_view; }
    Appearance* viewPointer() { return &m_view; }
    // The keys of the number pad and what they do now, as {key, symbol, text, title, other, on, row,
    // column, rows, columns}. Empty while it is closed.
    QVariantList keypad() const;
    int keypadPage() const { return m_input.keypadPage(); }
    QString keypadKey() const { return keyFor("app.keypad"); }
    // The menu bar, as {title, items}. An item is {place} for menuItem(), {title, items} for a menu of
    // its own, or empty for a line.
    QVariantList menus() const;
    QVariantList zoomMenu() const;
    // What a menu item is now, as {action, title, keys, reason, checkable, checked}.
    Q_INVOKABLE QVariantMap menuItem(int place) const;
    // The toolbars: by name for files and playback, and in order for notes. As {action, title, keys,
    // reason, on}, and for notes also {symbol, text, line}: `line` starts a new group.
    QVariantMap bar() const;
    QVariantList noteBar() const;
    QVariantList groupBar() const;
    // What else the start screen can do, as {action, title, keys}.
    QVariantList startKeys() const;

    // The settings, as {id, section, title, detail, options, chosen}. Options "Off" and "On" are a switch.
    QVariantList preferences() const;
    Q_INVOKABLE void changePreference(const QString& id, int option);
    QQuickWindow* front() const { return m_front; }
    void setFront(QQuickWindow* window);
    // Every window of the app says so here, so that keys go to the one in front and new keys can be
    // caught in any of them.
    Q_INVOKABLE void addWindow(QObject* window) { window->installEventFilter(this); }

    void ask(Choice choice);
    void notify(const QString& message, bool isError = false);
    void pickFile(FileWish wish);
    void update();

    // Returns false for keys that cannot be bound, such as Shift alone.
    bool handleKey(const QKeyEvent& event);
    // Runs a command that does not come from a key.
    void perform(const std::string& command, const Args& args = {});

    Q_INVOKABLE void pressKey(const QString& name); // named as in the key map
    // Commands that match the text, best first, as {action, title, keys, reason}. The reason says why
    // it cannot run now.
    Q_INVOKABLE QVariantList paletteItems(const QString& filter) const;
    Q_INVOKABLE void runAction(int action); // in allActions()
    Q_INVOKABLE void runCommand(const QString& command);
    Q_INVOKABLE void closeOverlay();
    // Where to put the Keypad, given its size and the main window: where it was left, if that is
    // still on a screen, or else in the corner at the lower right.
    Q_INVOKABLE QPoint keypadPlace(const QSize& size, const QRect& window) const;
    Q_INVOKABLE void keypadMoved(const QPoint& place) { m_view.setKeypadPlace(place); }
    Q_INVOKABLE void answer(const QString& text);
    Q_INVOKABLE void answerChoice(const QVariant& value);
    Q_INVOKABLE void cancelQuestion();
    // Answers that match the text, as {name, value}: staves to send to or instruments to add.
    Q_INVOKABLE QVariantList choices(const QString& filter) const;

    // For the mouse. They do nothing while something else waits for the user.
    Q_INVOKABLE void showTab(int scoreId);
    Q_INVOKABLE void closeTab(int scoreId);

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
    QString documentName() const;
    // Where to save something with this name: next to the score.
    QString suggestedFile(const QString& name) const;

Q_SIGNALS:
    void changed();
    // The text field has to show another word. `back` if it came from the right.
    void wordChanged(bool back);
    void positionTextChanged();
    void startItemsChanged();
    void newsChanged();
    void folderWanted(const QUrl& suggestion);
    void fileWanted(bool saving, const QUrl& suggestion, const QString& filter, const QString& suffix);
    // For screen readers: what just changed.
    void announce(const QString& text);
    void closeNow();
    void menuWanted();
    void menuOpenChanged();
    void frontChanged();
    void keypadCornerWanted();

protected:
    void timerEvent(QTimerEvent*) override;
    bool eventFilter(QObject* window, QEvent* event) override;

private:
    using Action = std::function<void()>;

    void newScore() override;
    void open() override;
    void save() override;
    void saveAs() override;
    void exportMusicXml() override;
    void print() override;
    void closeScore() override;
    void turnScore(int by) override;

    void showPalette() override;
    void showKeys() override;
    void showCheatSheet() override;
    void showPreferences() override;
    void showNews() override;
    void toggleKeypad() override;
    void turnKeypad(int by) override;
    void zoom(int by) override;
    void resizeInterface(int by) override;
    void toggleContrast() override;
    void chooseTheme(const std::string& name) override;
    void togglePaper() override;
    void openMenu() override { Q_EMIT menuWanted(); }
    void moveKeypad() override;

    // Whether a command makes sense on the page that is open.
    bool worksHere(const std::string& command) const;
    // What the interface shows for a command: {action, title, keys, reason}.
    QVariantMap describe(const std::string& command, const Args& args = {}) const;
    // How a key of the number pad or a button looks: its symbol, and whether it is on now.
    struct Face {
        int symbol = 0;
        bool on = false;
    };
    Face faceOf(const toccata::Action& action) const;
    // The best key for an action, for people, or an empty string.
    QString keyFor(const std::string& command, const Args& args = {}) const;
    void speak();
    // A score that is open in a tab.
    struct OpenScore {
        int id = 0;
        int number = 0; // tells scores without a name apart
        Editor::Session session; // while another one is shown; that one is in m_editor
        QString path;               // empty until the score is saved
        std::optional<Score> saved; // as it is in the file; nothing for recovered work
        std::optional<Score> autosaved;
        std::unique_ptr<Documents::Copy> copy;
    };
    OpenScore& now() { return m_open[size_t(m_current)]; }
    const OpenScore& now() const { return m_open[size_t(m_current)]; }
    const Score& scoreOf(const OpenScore& open) const;
    bool isUnsaved(const OpenScore& open) const;
    QString nameOf(const OpenScore& open) const;
    int tabOf(int scoreId) const; // -1 if it is not open
    int tabWithFile(const QString& path) const;
    void show(int tab);
    void remove(int tab);
    bool waits() const { return m_choice || m_overlay != NoOverlay || (asking() && !typing()); }
    // Puts the score that is shown aside, for another one.
    void putAside();

    // Runs the action once unsaved changes of the score that is shown are saved or given up.
    void leaveScore(const Action& next);
    // Asks about every open score with unsaved changes, except those that the user gave up.
    void leaveAll(const QList<int>& givenUp);
    void saveThen(const Action& next);
    void chooseScore(bool saving, const Action& next);
    void saveTo(const QString& path, const Action& next);
    bool openFile(const QString& path);
    void recover(const QList<Documents::Recovered>& copies);
    void addScore(Score score, const QString& path, bool isSaved);
    void autosave();
    void refreshStart();

    AppOptions m_options;
    Documents m_documents;
    Player m_player;
    Editor m_editor;
    CommandRegistry m_commands;
    InputEngine m_input;
    Appearance m_view;
    QString m_notice;
    QString m_dragged;
    bool m_noticeIsError = false;
    KeyScreen m_keys;
    PrintScreen m_print;
    Overlay m_overlay = NoOverlay;
    QVariantList m_news;
    bool m_newsAfterUpdate = false;
    QString m_spoken; // the last position that was announced
    bool m_spokenWriting = false;
    int m_timer = 0;
    bool m_menuOpen = false;
    QPointer<QQuickWindow> m_front; // the pop-up window that waits for the user, if any
    bool m_altAlone = false; // Alt went down and nothing else happened since

    Page m_page = StartPage;
    std::vector<OpenScore> m_open; // in the order of the tabs
    int m_current = 0;
    int m_lastId = 0;
    QTimer m_autosaveTimer;
    std::optional<Choice> m_choice;
    std::function<void(const QString&)> m_afterDialog;
    bool m_closing = false;
    QVariantList m_startItems;
    QList<Documents::Recovered> m_recovered;
};

} // namespace toccata
