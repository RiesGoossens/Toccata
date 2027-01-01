#include "app/controller.h"

#include "app/news.h"
#include "platform/keys.h"

#include "model/instruments.h"

#include <QDir>
#include <QGuiApplication>
#include <QScreen>
#include <QFile>
#include <QLocale>
#include <QStandardPaths>
#include <QKeyEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QVariantMap>
#include <algorithm>
#include <utility>

namespace toccata {
namespace {

std::string soundOf(int program)
{
    QFile file(QStringLiteral(":/resources/sounds/gm%1.sf3").arg(program));
    return file.open(QIODevice::ReadOnly) ? file.readAll().toStdString() : std::string();
}

Score emptyScore() { return makeScore({violin(), viola()}, 8); }

QVariantMap item(const char* kind, const QString& title, const QString& detail, const QString& key)
{
    return {{QStringLiteral("kind"), QString::fromLatin1(kind)},
            {QStringLiteral("title"), title},
            {QStringLiteral("detail"), detail},
            {QStringLiteral("key"), key}};
}

} // namespace

Controller::Controller(AppOptions options, QObject* parent)
    : QObject(parent)
    , m_options(std::move(options))
    , m_documents(m_options.dataFolder)
    , m_player(soundOf, m_options.silent)
    , m_editor(emptyScore(), &m_player, this, this)
    , m_input(m_editor, m_commands, KeyMap())
    , m_view(m_options.dataFolder)
    , m_keys(*this, m_options.dataFolder)
    , m_print(*this, m_options.dataFolder, m_options.printToFile)
{
    connect(this, &Controller::changed, this, &Controller::positionTextChanged);
    m_input.setKeymap(m_keys.settings().keys());
    connect(&m_keys, &KeyScreen::changed, this, [this] { m_input.setKeymap(m_keys.settings().keys()); });
    connect(&m_view, &Appearance::changed, this, &Controller::changed);
    m_autosaveTimer.setSingleShot(true);
    m_autosaveTimer.setInterval(2000);
    connect(&m_autosaveTimer, &QTimer::timeout, this, &Controller::autosave);
    refreshStart();
    if (!m_options.startScreen)
        addScore(emptyScore(), {}, true);
    if (!m_options.file.isEmpty())
        openFile(QFileInfo(m_options.file).absoluteFilePath());
}

const Score& Controller::scoreOf(const OpenScore& open) const
{
    return &open == &now() ? m_editor.score() : open.session.doc.score;
}

bool Controller::isUnsaved(const OpenScore& open) const
{
    return !(open.saved && open.saved->isSameVersion(scoreOf(open)));
}

QString Controller::nameOf(const OpenScore& open) const
{
    if (!open.path.isEmpty())
        return QFileInfo(open.path).completeBaseName();
    const std::string& title = scoreOf(open).title;
    if (!title.empty())
        return QString::fromStdString(title);
    return open.number > 1 ? tr("Untitled %1").arg(open.number) : tr("Untitled");
}

int Controller::tabOf(int scoreId) const
{
    const auto found = std::ranges::find(m_open, scoreId, &OpenScore::id);
    return found == m_open.end() ? -1 : int(found - m_open.begin());
}

int Controller::tabWithFile(const QString& path) const
{
    // QFileInfo compares files, not how their names are written.
    const auto found = std::ranges::find_if(m_open, [&](const OpenScore& open) {
        return !open.path.isEmpty() && (open.path == path || QFileInfo(open.path) == QFileInfo(path));
    });
    return found == m_open.end() ? -1 : int(found - m_open.begin());
}

QString Controller::documentName() const { return m_open.empty() ? tr("Untitled") : nameOf(now()); }

QVariantList Controller::tabs() const
{
    QVariantList out;
    for (const OpenScore& open : m_open) {
        QString name = nameOf(open);
        // The same file name twice: the folder says which is which.
        const bool twice = !open.path.isEmpty() && std::ranges::any_of(m_open, [&](const OpenScore& other) {
            return &other != &open && !other.path.isEmpty() && nameOf(other).compare(name, Qt::CaseInsensitive) == 0;
        });
        if (twice)
            name = tr("%1 (%2)").arg(name, QFileInfo(open.path).dir().dirName());
        out.append(QVariantMap{{QStringLiteral("id"), open.id},
                               {QStringLiteral("name"), name},
                               {QStringLiteral("detail"), open.path.isEmpty() ? tr("Not saved yet") : QDir::toNativeSeparators(open.path)},
                               {QStringLiteral("unsaved"), isUnsaved(open)}});
    }
    return out;
}

QString Controller::suggestedFile(const QString& name) const
{
    const QString path = m_open.empty() ? QString() : now().path;
    return (path.isEmpty() ? QString() : QFileInfo(path).path() + u'/') + Documents::fileName(name);
}

QString Controller::windowTitle() const
{
    if (m_page != ScorePage)
        return QStringLiteral("Toccata");
    return documentName() + (hasUnsavedChanges() ? QStringLiteral("* \u2013 Toccata") : QStringLiteral(" \u2013 Toccata"));
}

QString Controller::message() const
{
    return m_notice.isEmpty() ? QString::fromStdString(m_input.message()) : m_notice;
}

QString Controller::inputText() const
{
    static const char* const names[] = {"Whole", "Half", "Quarter", "8th", "16th", "32nd", "64th"};
    QString text = QString::fromLatin1(names[int(m_editor.inputDuration.value)]);
    if (m_editor.inputTuplet)
        text += m_editor.inputTuplet == 5 ? tr(" quintuplet") : tr(" triplet");
    if (m_editor.inputDuration.dots)
        text = (m_editor.inputDuration.dots > 1 ? tr("Double-dotted ") : tr("Dotted ")) + text.toLower();
    if (m_editor.inputAccidental) {
        const int alter = *m_editor.inputAccidental;
        text += alter == 0 ? tr(", next natural")
            : alter < 0    ? (alter < -1 ? tr(", next double flat") : tr(", next flat"))
                           : (alter > 1 ? tr(", next double sharp") : tr(", next sharp"));
    }
    if (m_editor.doc.slurNext || m_editor.doc.slurFrom)
        text += tr(", slur");
    if (m_editor.doc.voice > 0)
        text = tr("Voice %1: %2").arg(m_editor.doc.voice + 1).arg(text);
    return text;
}

int Controller::selectedVoice() const
{
    const auto& selection = m_editor.doc.selection;
    return selection && selection->voice ? *selection->voice + 1 : 0;
}

QVariantList Controller::hints() const
{
    QVariantList out;
    for (const Hint& hint : m_input.hints()) {
        QVariantList keys;
        for (const std::string& key : hint.keys) {
            keys.append(QVariantMap{{QStringLiteral("key"), QString::fromStdString(key)},
                                    {QStringLiteral("text"), QString::fromStdString(keysForDisplay(key))}});
        }
        out.append(QVariantMap{{QStringLiteral("keys"), keys},
                               {QStringLiteral("label"), QString::fromStdString(hint.label)}});
    }
    return out;
}

QString Controller::question() const
{
    switch (m_input.prompt()) {
    case PromptKind::GoTo: return tr("Go to bar, instrument or rehearsal mark");
    case PromptKind::SendTo: return tr("Send to instrument");
    case PromptKind::Transpose: return tr("Transpose by interval (-8 is an octave down) or to a key (D, Bb, F#m)");
    case PromptKind::Key: {
        const bool transposes = m_editor.score().written(m_editor.doc.staff, 0, {}).step != 0;
        return transposes ? tr("Key signature at concert pitch (D, Bb, F#m)") : tr("Key signature (D, Bb, F#m)");
    }
    case PromptKind::Lyrics: return m_input.typing() && m_input.typing()->verse() > 0
        ? tr("Lyrics, verse %1: space or - goes to the next note, _ holds a syllable, Enter is done").arg(m_input.typing()->verse() + 1)
        : tr("Lyrics: space or - goes to the next note, _ holds a syllable, Down starts the next verse, Enter is done");
    case PromptKind::Chords: return tr("Chord symbols: space goes to the next beat, | to the next bar, Enter is done");
    case PromptKind::Tempo: return tr("Tempo from this bar on, such as 120 or Allegro 120");
    case PromptKind::Instrument: return tr("Add an instrument");
    case PromptKind::Title: return tr("Title");
    case PromptKind::Composer: return tr("Composer");
    case PromptKind::Text: return tr("Text above this staff");
    case PromptKind::BarText: return tr("Text for everybody, above this bar");
    case PromptKind::Fingering: return tr("Fingerings: space goes to the next note, + is for a chord (1+3), Enter is done");
    case PromptKind::Graces: return tr("Grace notes before this note (D E, F#, D5; + joins notes, empty removes them)");
    case PromptKind::Ending: return tr("Ending of these bars (1, or 1, 2 for both; empty removes it)");
    case PromptKind::Times: return tr("How often is the repeat played?");
    case PromptKind::Pickup: return tr("Beats in the pickup bar (1, or a length such as 3/8; empty removes it)");
    case PromptKind::Time: return tr("Time signature (3/4, 6/8)");
    case PromptKind::None: break;
    }
    return {};
}

QPoint Controller::keypadPlace(const QSize& size, const QRect& window) const
{
    constexpr int gap = 24;
    constexpr int statusBar = 120;
    constexpr int titleBar = 32; // its own, above the place that Qt counts from
    QPoint place = window.bottomRight() - QPoint(size.width() + gap, size.height() + statusBar);
    const QScreen* screen = QGuiApplication::screenAt(window.center());
    if (const auto left = m_view.keypadPlace()) {
        // Its top must show, or it cannot be dragged. Otherwise that screen is gone.
        if (const QScreen* there = QGuiApplication::screenAt(*left + QPoint(size.width() / 2, gap))) {
            place = *left;
            screen = there;
        }
    }
    const QRect room = (screen ? screen : QGuiApplication::primaryScreen())->availableGeometry();
    return {std::max(room.left(), std::min(place.x(), room.right() + 1 - size.width())),
            std::max(room.top() + titleBar, std::min(place.y(), room.bottom() + 1 - size.height()))};
}

bool Controller::handleKey(const QKeyEvent& event)
{
    const std::string name = keyName(event);
    if (name.empty() || m_page != ScorePage)
        return false;
    if (m_choice || m_overlay != NoOverlay)
        return true;
    // Holding a key repeats movement, but must not write a run of notes.
    if (event.isAutoRepeat() && !m_input.mayRepeat(name))
        return true;
    m_notice.clear();
    m_input.press(name);
    update();
    return true;
}

void Controller::pressKey(const QString& name)
{
    if (m_page != ScorePage || m_choice || m_overlay != NoOverlay)
        return;
    m_notice.clear();
    m_input.press(name.toStdString());
    update();
}

void Controller::perform(const std::string& command, const Args& args)
{
    if (m_choice)
        return;
    m_notice.clear();
    m_input.run(command, args);
    update();
}

void Controller::answer(const QString& text)
{
    m_input.submitPrompt(text.toStdString());
    update();
}

void Controller::typeText(const QString& text)
{
    const bool moved = m_input.type(text.toStdString());
    update();
    if (moved)
        Q_EMIT wordChanged(false);
}

bool Controller::moveTyping(int by)
{
    if (!m_input.moveTyping(by))
        return false;
    update();
    Q_EMIT wordChanged(by < 0);
    return true;
}

void Controller::finishTyping()
{
    m_input.finishTyping();
    update();
}

void Controller::typeVerse(int by)
{
    m_input.typeVerse(by);
    update();
    Q_EMIT wordChanged(false);
}

void Controller::answerChoice(const QVariant& value)
{
    if (m_input.prompt() == PromptKind::Instrument)
        m_input.chooseInstrument(value.toString().toStdString());
    else
        m_input.chooseSendTarget(value.toInt());
    update();
}

void Controller::cancelQuestion()
{
    m_input.cancelPrompt();
    update();
}

QVariantList Controller::choices(const QString& filter) const
{
    QVariantList out;
    if (m_input.prompt() == PromptKind::Instrument) {
        for (const Instrument& instrument : findInstruments(filter.trimmed().toStdString())) {
            out.append(QVariantMap{{QStringLiteral("name"), QString::fromStdString(instrument.name)},
                                   {QStringLiteral("value"), QString::fromStdString(instrument.id)}});
        }
        return out;
    }
    for (int staff : sendTargets(m_editor, filter.trimmed().toStdString())) {
        out.append(QVariantMap{
            {QStringLiteral("name"), QString::fromStdString(m_editor.score().staffName(staff))},
            {QStringLiteral("value"), staff}});
    }
    return out;
}

void Controller::update()
{
    if (playing() && !m_timer)
        m_timer = startTimer(50);
    if (hasUnsavedChanges() && !m_autosaveTimer.isActive()
        && !(now().autosaved && now().autosaved->isSameVersion(m_editor.score())))
        m_autosaveTimer.start();
    Q_EMIT changed();
    speak();
}

void Controller::timerEvent(QTimerEvent*)
{
    if (playing())
        return;
    killTimer(m_timer);
    m_timer = 0;
    m_player.stop(); // the music ended by itself; let go of the sound device
    Q_EMIT changed();
}

void Controller::showDrag(const QString& text)
{
    if (m_dragged == text)
        return;
    m_dragged = text;
    Q_EMIT positionTextChanged();
}

void Controller::notify(const QString& message, bool isError)
{
    m_notice = message;
    m_noticeIsError = isError;
}

QVariantMap Controller::choice() const
{
    if (!m_choice)
        return {};
    QVariantList buttons;
    for (const Choice::Button& button : m_choice->buttons)
        buttons.append(QVariantMap{{QStringLiteral("key"), button.key}, {QStringLiteral("label"), button.label}});
    return {{QStringLiteral("text"), m_choice->text}, {QStringLiteral("buttons"), buttons}};
}

void Controller::ask(Choice choice)
{
    m_choice = std::move(choice);
    update();
}

void Controller::choose(int button)
{
    if (!m_choice || button < 0 || button >= m_choice->buttons.size())
        return;
    const Action action = m_choice->buttons[button].action;
    m_choice.reset();
    if (action)
        action();
    update();
}

bool Controller::hasUnsavedChanges() const
{
    return !m_open.empty() && isUnsaved(now());
}

void Controller::leaveScore(const Action& next)
{
    if (!hasUnsavedChanges()) {
        next();
        return;
    }
    ask({tr("Save the changes to %1?").arg(documentName()),
         {{QStringLiteral("S"), tr("Save"), [this, next] { saveThen(next); }},
          {QStringLiteral("D"), tr("Don\u2019t save"), next},
          {QStringLiteral("Esc"), tr("Cancel"), {}}}});
}

void Controller::saveThen(const Action& next)
{
    if (now().path.isEmpty())
        chooseScore(true, next);
    else
        saveTo(now().path, next);
}

void Controller::chooseScore(bool saving, const Action& next)
{
    pickFile({.saving = saving,
              .suggestion = suggestedFile(saving ? documentName() + QStringLiteral(".toccata") : QString()),
              .filter = saving ? tr("Toccata scores (*.toccata)") : tr("Scores (*.toccata *.musicxml *.mxl *.xml)"),
              .suffix = QStringLiteral("toccata"),
              .then = [this, saving, next](const QString& path) {
        if (saving)
            saveTo(path, next);
        else
            openFile(path);
    }});
}

void Controller::pickFile(FileWish wish)
{
    m_afterDialog = std::move(wish.then);
    if (m_options.chooseFile) {
        const QString path = m_options.chooseFile(wish.saving);
        if (path.isEmpty())
            fileCancelled();
        else
            fileChosen(QUrl::fromLocalFile(path));
        return;
    }
    QString suggestion = wish.suggestion;
    if (!suggestion.contains(u'/'))
        suggestion = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + u'/' + suggestion;
    if (wish.folder)
        Q_EMIT folderWanted(QUrl::fromLocalFile(suggestion));
    else
        Q_EMIT fileWanted(wish.saving, QUrl::fromLocalFile(suggestion), wish.filter, wish.suffix);
}

void Controller::fileChosen(const QUrl& file)
{
    if (const auto then = std::exchange(m_afterDialog, {}))
        then(file.toLocalFile());
    update();
}

void Controller::fileCancelled()
{
    m_afterDialog = {};
    update();
}

void Controller::saveTo(const QString& path, const Action& next)
{
    if (const int tab = tabWithFile(path); tab >= 0 && tab != m_current) {
        notify(tr("Not saved. %1 is open in another tab. Close it first, or choose another name.").arg(QFileInfo(path).fileName()), true);
        return;
    }
    const Score score = m_editor.score();
    if (const QString error = Documents::save(path, score); !error.isEmpty()) {
        notify(error, true);
        return;
    }
    now().path = path;
    now().saved = score;
    m_autosaveTimer.stop();
    now().autosaved.reset();
    now().copy->clear();
    m_documents.addRecent(path);
    notify(tr("Saved %1.").arg(QFileInfo(path).fileName()));
    if (next)
        next();
}

bool Controller::openFile(const QString& path)
{
    if (const int tab = tabWithFile(path); tab >= 0) {
        show(tab);
        notify(tr("%1 was open already.").arg(QFileInfo(path).fileName()));
        return true;
    }
    Score score;
    QStringList remarks;
    if (const QString error = Documents::load(path, score, &remarks); !error.isEmpty()) {
        notify(error, true);
        return false;
    }
    if (Documents::isImport(path)) {
        // The other program's file stays as it is, so this is new work.
        addScore(std::move(score), {}, false);
        const QString name = QFileInfo(path).fileName();
        if (remarks.isEmpty()) {
            notify(tr("Imported %1. Press %2 to save it as a Toccata score.").arg(name, keyFor("file.save")));
        } else {
            constexpr qsizetype most = 8;
            const qsizetype more = remarks.size() - most;
            if (more > 0)
                remarks = remarks.mid(0, most) << tr("And %1 more.").arg(more);
            ask({tr("Imported %1, with these differences:").arg(name) + QStringLiteral("\n\n\u2022 ") + remarks.join(QStringLiteral("\n\u2022 ")),
                 {{QStringLiteral("Esc"), tr("Close"), {}}}});
        }
        return true;
    }
    addScore(std::move(score), path, true);
    m_documents.addRecent(path);
    return true;
}

void Controller::recover(const QList<Documents::Recovered>& copies)
{
    const int first = int(m_open.size());
    QString problem;
    for (const Documents::Recovered& copy : copies) {
        Score score;
        if (const QString error = Documents::load(copy.file, score); !error.isEmpty()) {
            problem = error;
            continue;
        }
        // Of two copies of one file, the newest keeps its name. The other one gets a new name when it is saved.
        addScore(std::move(score), tabWithFile(copy.original) < 0 ? copy.original : QString(), false);
        // The old copy goes only once this session has its own.
        autosave();
        if (now().autosaved)
            Documents::discard(copy);
        else
            problem = m_notice;
    }
    const int count = int(m_open.size()) - first;
    if (count > 0)
        show(first);
    if (!problem.isEmpty())
        notify(problem, true);
    else
        notify(count > 1 ? tr("Recovered %1 scores. Press %2 in each of them to save it.").arg(count).arg(keyFor("file.save"))
                         : tr("Recovered. Press %1 to save it.").arg(keyFor("file.save")));
}

void Controller::putAside()
{
    m_input.reset();
    m_notice.clear();
    m_autosaveTimer.stop();
    if (m_open.empty())
        return;
    if (!(now().autosaved && now().autosaved->isSameVersion(m_editor.score())))
        autosave();
    m_editor.swap(now().session);
}

void Controller::addScore(Score score, const QString& path, bool isSaved)
{
    putAside();
    int number = 1;
    while (path.isEmpty() && std::ranges::any_of(m_open, [&](const OpenScore& open) { return open.path.isEmpty() && open.number == number; }))
        ++number;
    m_editor.open(std::move(score));
    m_current = int(m_open.size());
    OpenScore& open = m_open.emplace_back();
    open.id = ++m_lastId;
    open.number = number;
    open.path = path;
    open.copy = m_documents.newCopy();
    if (isSaved)
        open.saved = m_editor.score();
    m_page = ScorePage;
    m_overlay = NoOverlay;
    m_spoken.clear();
}

void Controller::show(int tab)
{
    m_page = ScorePage;
    m_overlay = NoOverlay;
    if (tab == m_current)
        return;
    putAside();
    m_current = tab;
    m_editor.swap(now().session);
    m_spoken.clear();
}

void Controller::remove(int tab)
{
    m_open[size_t(tab)].copy->clear();
    if (tab != m_current) {
        m_open.erase(m_open.begin() + tab);
        m_current -= tab < m_current;
        return;
    }
    // The one after it takes its place, or else the one before.
    m_input.reset();
    m_autosaveTimer.stop();
    m_open.erase(m_open.begin() + tab);
    m_current = std::max(0, std::min(tab, int(m_open.size()) - 1));
    if (m_open.empty()) {
        m_editor.open(emptyScore());
        m_page = StartPage;
        refreshStart();
    } else {
        Editor::Session closed = std::exchange(now().session, {});
        m_editor.swap(closed);
    }
    m_spoken.clear();
}

void Controller::closeScore()
{
    if (m_open.empty())
        return;
    const QString name = documentName();
    leaveScore([this, name, id = scoreId()] {
        if (const int tab = tabOf(id); tab >= 0)
            remove(tab);
        notify(tr("Closed %1.").arg(name));
    });
}

void Controller::turnScore(int by)
{
    const int count = int(m_open.size());
    if (count < 2) {
        notify(tr("No other score is open."), true);
        return;
    }
    const int tab = ((m_current + by) % count + count) % count;
    show(tab);
    notify(tr("%1, score %2 of %3").arg(tabs()[tab].toMap()[QStringLiteral("name")].toString()).arg(tab + 1).arg(count));
}

void Controller::showTab(int scoreId)
{
    const int tab = tabOf(scoreId);
    if (tab < 0 || waits() || !m_input.finishTyping())
        return;
    show(tab);
    update();
}

void Controller::closeTab(int scoreId)
{
    const int tab = tabOf(scoreId);
    if (tab < 0 || waits() || !m_input.finishTyping())
        return;
    m_notice.clear();
    if (tab != m_current && !isUnsaved(m_open[size_t(tab)])) {
        remove(tab);
    } else {
        show(tab); // what the question is about
        closeScore();
    }
    update();
}

void Controller::autosave()
{
    if (!hasUnsavedChanges())
        return;
    const Score score = m_editor.score();
    if (const QString error = now().copy->write(score, now().path); !error.isEmpty()) {
        notify(tr("The recovery copy could not be written, so save your work. %1").arg(error), true);
        Q_EMIT changed();
        return;
    }
    now().autosaved = score;
}

void Controller::newScore()
{
    m_page = NewScorePage;
    m_overlay = NoOverlay;
}

void Controller::open() { chooseScore(false, {}); }

void Controller::save()
{
    saveThen({});
}

void Controller::saveAs()
{
    chooseScore(true, {});
}

void Controller::exportMusicXml()
{
    pickFile({.saving = true, .suggestion = suggestedFile(documentName() + QStringLiteral(".musicxml")),
              .filter = tr("MusicXML files (*.musicxml)"), .suffix = QStringLiteral("musicxml"), .then = [this](const QString& path) {
        const QString error = Documents::exportMusicXml(path, m_editor.score());
        notify(error.isEmpty() ? tr("Exported to %1.").arg(QFileInfo(path).fileName()) : error, !error.isEmpty());
    }});
}

void Controller::print()
{
    m_print.begin();
    m_overlay = PrintOverlay;
}

bool Controller::readyToClose()
{
    if (m_choice)
        return false;
    if (!m_input.finishTyping())
        m_input.cancelPrompt(); // it makes no sense yet, so there is nothing to keep
    m_keys.cancelCapture();
    if (!m_closing && std::ranges::any_of(m_open, [this](const OpenScore& open) { return isUnsaved(open); })) {
        leaveAll({});
        return false;
    }
    m_autosaveTimer.stop();
    for (OpenScore& open : m_open)
        open.copy->clear(); // it may hold changes that were undone since
    return true;
}

void Controller::leaveAll(const QList<int>& givenUp)
{
    // The one that is shown comes first, then the others in the order of the tabs.
    for (int i = 0; i < int(m_open.size()); ++i) {
        const int tab = (m_current + i) % int(m_open.size());
        const int id = m_open[size_t(tab)].id;
        if (givenUp.contains(id) || !isUnsaved(m_open[size_t(tab)]))
            continue;
        if (tab != m_current)
            show(tab);
        leaveScore([this, given = givenUp + QList<int>{id}] { leaveAll(given); });
        return;
    }
    m_closing = true;
    Q_EMIT closeNow();
}

void Controller::refreshStart()
{
    m_recovered = m_documents.recovered();
    m_startItems.clear();
    if (m_recovered.size() > 1)
        m_startItems.append(item("recoverAll", m_recovered.size() == 2 ? tr("Recover both scores") : tr("Recover all %1 scores").arg(m_recovered.size()), tr("Each opens in its own tab"), QStringLiteral("R")));
    for (const Documents::Recovered& copy : m_recovered) {
        const QString when = QLocale().toString(copy.when, QLocale::ShortFormat);
        m_startItems.append(item("recovered", tr("Recover %1").arg(copy.title),
                                 copy.original.isEmpty() ? tr("Unsaved work from %1").arg(when)
                                                         : tr("Unsaved changes from %1 to %2")
                                                               .arg(when, QDir::toNativeSeparators(copy.original)),
                                 {}));
    }
    m_startItems.append(item("new", tr("New score"), {}, QStringLiteral("N")));
    m_startItems.append(item("open", tr("Open a file"), {}, QStringLiteral("O")));
    int number = 1;
    for (const QString& path : m_documents.recent()) {
        QVariantMap entry = item("recent", QFileInfo(path).completeBaseName(),
                                 QDir::toNativeSeparators(QFileInfo(path).path()), QString::number(number++));
        entry.insert(QStringLiteral("path"), path);
        m_startItems.append(entry);
    }
    Q_EMIT startItemsChanged();
}

void Controller::activateStartItem(int index)
{
    if (index < 0 || index >= m_startItems.size() || m_choice || m_page != StartPage)
        return;
    m_notice.clear();
    const QVariantMap chosen = m_startItems[index].toMap();
    const QString kind = chosen.value(QStringLiteral("kind")).toString();
    if (kind == QLatin1String("recovered"))
        recover({m_recovered[index - (m_recovered.size() > 1)]});
    else if (kind == QLatin1String("recoverAll"))
        recover(m_recovered);
    else if (kind == QLatin1String("new"))
        newScore();
    else if (kind == QLatin1String("open"))
        open();
    else
        openFile(chosen.value(QStringLiteral("path")).toString());
    update();
}

void Controller::discardStartItem(int index)
{
    if (m_recovered.size() > 1)
        --index; // the first item is for all of them
    if (index < 0 || index >= m_recovered.size() || m_choice)
        return;
    const Documents::Recovered copy = m_recovered[index];
    ask({tr("Delete the recovered copy of %1? This cannot be undone.").arg(copy.title),
         {{QStringLiteral("D"), tr("Delete"), [this, copy] {
               Documents::discard(copy);
               refreshStart();
           }},
          {QStringLiteral("Esc"), tr("Cancel"), {}}}});
}

QVariantList Controller::instrumentChoices(const QString& filter) const
{
    QVariantList out;
    for (const Instrument& instrument : findInstruments(filter.trimmed().toStdString())) {
        out.append(QVariantMap{{QStringLiteral("name"), QString::fromStdString(instrument.name)},
                               {QStringLiteral("id"), QString::fromStdString(instrument.id)}});
    }
    return out;
}

QVariantMap Controller::createScore(const QVariantMap& form)
{
    const auto text = [&](const char* name) { return form.value(QString::fromLatin1(name)).toString().trimmed(); };
    const auto wrong = [](const char* field, const QString& message) {
        return QVariantMap{{QStringLiteral("field"), QString::fromLatin1(field)}, {QStringLiteral("message"), message}};
    };
    std::vector<Instrument> instruments;
    for (const QVariant& id : form.value(QStringLiteral("instruments")).toList()) {
        if (const Instrument* instrument = instrumentById(id.toString().toStdString()))
            instruments.push_back(*instrument);
    }
    if (instruments.empty())
        return wrong("instruments", tr("Add at least one instrument."));
    const auto key = keyFromText(text("key").toStdString());
    if (!key)
        return wrong("key", tr("Type a key such as D, Bb or F#m."));
    auto info = timeFromText(text("time").toStdString());
    if (!info)
        return wrong("time", tr("Type a time signature such as 3/4 or 6/8."));
    info->fifths = *key;
    bool ok = false;
    const int tempo = text("tempo").toInt(&ok);
    if (!ok || tempo < 20 || tempo > 400)
        return wrong("tempo", tr("Type a tempo from 20 to 400."));
    const int bars = text("bars").toInt(&ok);
    if (!ok || bars < 1 || bars > 2000)
        return wrong("bars", tr("Type a number of bars from 1 to 2000."));

    Score score = makeScore(instruments, bars, *info);
    score.title = text("title").toStdString();
    score.composer = text("composer").toStdString();
    score.barInfo[0].tempo = tempo;
    addScore(std::move(score), {}, true);
    update();
    return {};
}

QString Controller::keyFor(const std::string& command, const Args& args) const
{
    const std::vector<std::string> keys = m_input.keysFor(command, args);
    return keys.empty() ? QString() : QString::fromStdString(keysForDisplay(keys.front()));
}

bool Controller::worksHere(const std::string& command) const
{
    if (m_page == ScorePage)
        return true;
    return command == "app.palette" || command == "app.keys" || command == "app.cheatSheet" || command == "app.preferences" || command == "app.news" || command == "view.size"
        || command == "view.contrast" || command == "view.theme" || command == "view.paper" || command == "file.open" || (command == "file.new" && m_page == StartPage);
}

void Controller::setFront(QQuickWindow* window)
{
    if (m_front == window)
        return;
    m_front = window;
    Q_EMIT frontChanged();
}

bool Controller::eventFilter(QObject* window, QEvent* event)
{
    // A pop-up window takes a moment to get the keyboard. What is typed until then is meant for it.
    if (m_front && window != m_front
        && (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease || event->type() == QEvent::ShortcutOverride)) {
        if (eventFilter(m_front, event))
            return true;
        event->ignore();
        QQuickItem* item = m_front->contentItem();
        while (QQuickItem* inner = item->scopedFocusItem())
            item = inner;
        for (; item && !event->isAccepted(); item = item->parentItem())
            QCoreApplication::sendEvent(item, event);
        return true;
    }
    // Alt alone opens the menu bar, as in other programs. Not after Alt+Up, or Alt+Tab to another window.
    const bool isAlt = (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease)
        && static_cast<const QKeyEvent*>(event)->key() == Qt::Key_Alt;
    if (isAlt && event->type() == QEvent::KeyPress) {
        const auto* key = static_cast<const QKeyEvent*>(event);
        if (!key->isAutoRepeat())
            m_altAlone = !m_menuOpen && !key->modifiers().testAnyFlags(Qt::ControlModifier | Qt::ShiftModifier); // an open menu closes
        return false;
    }
    if (isAlt && event->type() == QEvent::KeyRelease) {
        if (std::exchange(m_altAlone, false) && m_page == ScorePage && m_overlay == NoOverlay && !m_choice && !asking())
            Q_EMIT menuWanted();
        return false;
    }
    // A key that opens a menu, such as Alt+F, comes only as ShortcutOverride.
    const bool otherKey = event->type() == QEvent::ShortcutOverride && static_cast<const QKeyEvent*>(event)->key() != Qt::Key_Alt;
    if (otherKey || event->type() == QEvent::KeyPress || event->type() == QEvent::MouseButtonPress || event->type() == QEvent::Wheel
        || event->type() == QEvent::FocusOut || event->type() == QEvent::WindowDeactivate)
        m_altAlone = false;
    if (otherKey) {
        // The menu bar's letters work only while the score is in front, and a key that the user gave to
        // an action goes before them.
        const std::string name = keyName(static_cast<const QKeyEvent&>(*event));
        const bool inFront = m_page == ScorePage && m_overlay == NoOverlay && !m_choice && !asking();
        if (inFront && (name.empty() || !m_input.bindingFor(name)))
            return false;
        event->accept();
        return true;
    }
    if (event->type() != QEvent::KeyPress)
        return QObject::eventFilter(window, event);
    const auto& key = static_cast<const QKeyEvent&>(*event);
    if (m_keys.capturing()) {
        if (m_choice)
            return false;
        m_keys.capture(key);
        return true;
    }
    // The score has its own way in. Other pages know only commands for the window, and only on keys
    // that cannot be text.
    if (m_choice || m_overlay != NoOverlay || m_page == ScorePage || key.isAutoRepeat())
        return false;
    const std::string name = keyName(key);
    const bool text = name.size() < 2 || !(name.find("Ctrl+") == 0 || name.find("Alt+") == 0 || name[0] == 'F');
    const Binding* binding = text ? nullptr : m_input.keymap().find("edit", name);
    if (!binding || !worksHere(binding->what().command))
        return false;
    const toccata::Action action = binding->what();
    perform(action.command, action.args);
    return true;
}

QVariantList Controller::paletteItems(const QString& filter) const
{
    struct Found {
        int action;
        int score;
    };
    std::vector<Found> found;
    QStringList titles;
    const std::vector<toccata::Action>& actions = allActions();
    const std::string mode = writing() ? "write" : "edit";
    for (const std::string& wanted : {mode, std::string("any")}) {
        for (int i = 0; i < int(actions.size()); ++i) {
            const toccata::Action& action = actions[size_t(i)];
            const QString title = QString::fromStdString(action.title);
            if (action.mode != wanted || action.command == "app.palette" || !worksHere(action.command) || titles.contains(title))
                continue;
            if (const auto score = searchScore(action, filter.toStdString())) {
                titles.append(title); // some actions come in one form for each mode and one for both
                found.push_back({i, *score});
            }
        }
    }
    std::ranges::stable_sort(found, {}, &Found::score);
    QVariantList out;
    for (const Found& f : found) {
        const toccata::Action& action = actions[size_t(f.action)];
        QStringList keys;
        for (int i = 0; i < int(actions.size()); ++i) {
            const toccata::Action& same = actions[size_t(i)];
            if (same.title != action.title || (same.mode != mode && same.mode != "any"))
                continue;
            for (const std::string& k : m_input.keymap().keysOf(i)) {
                if (k.find("Num") == std::string::npos && keys.size() < 2)
                    keys.append(QString::fromStdString(keysForDisplay(k)));
            }
        }
        const Command* command = m_commands.find(action.command);
        out.append(QVariantMap{{QStringLiteral("action"), f.action},
                               {QStringLiteral("title"), QString::fromStdString(action.title)},
                               {QStringLiteral("keys"), keys},
                               {QStringLiteral("reason"), command->unavailable ? QString::fromStdString(command->unavailable(m_editor)) : QString()}});
    }
    return out;
}

void Controller::runAction(int index)
{
    if (index < 0 || index >= int(allActions().size()) || m_choice)
        return;
    const toccata::Action& action = allActions()[size_t(index)];
    if (!worksHere(action.command))
        return;
    m_overlay = NoOverlay;
    perform(action.command, action.args);
}

void Controller::closeOverlay()
{
    m_keys.cancelCapture();
    if (m_overlay == PrintOverlay) {
        m_notice.clear(); // it was about that page
        m_print.end();
    }
    m_overlay = NoOverlay;
    update();
}

void Controller::runCommand(const QString& command)
{
    if (const int action = findAction("any", command.toStdString(), {}); action >= 0)
        runAction(action);
}

void Controller::showPalette() { m_overlay = PaletteOverlay; }
void Controller::showKeys() { m_overlay = KeysOverlay; }
void Controller::showCheatSheet() { m_overlay = CheatSheetOverlay; }
void Controller::showPreferences() { m_overlay = PreferencesOverlay; }
void Controller::showNews()
{
    m_news = newsAfter(listOfChanges(), {});
    m_newsAfterUpdate = false;
    Q_EMIT newsChanged();
    m_overlay = NewsOverlay;
}

void Controller::begin()
{
    if (!m_options.tellNews)
        return;
    m_news = newsOnStart(m_options.dataFolder, QStringLiteral(TOCCATA_VERSION), listOfChanges());
    if (m_news.isEmpty())
        return;
    m_newsAfterUpdate = true;
    Q_EMIT newsChanged();
    m_overlay = NewsOverlay;
    update();
}

void Controller::toggleKeypad()
{
    m_view.setKeypad(!m_view.keypad());
    m_input.setKeypadPage(1); // the number pad must not do something that cannot be seen
}

void Controller::turnKeypad(int)
{
    // There are two pages, so next and previous are the same.
    if (!m_view.keypad())
        m_view.setKeypad(true);
    m_input.setKeypadPage(m_input.keypadPage() == 1 ? 2 : 1);
    notify(m_input.keypadPage() == 1 ? tr("The number pad sets notes.") : tr("The number pad moves around."));
}

void Controller::zoom(int by) { notify(tr("Zoom %1%").arg(m_view.changeZoom(by))); }
void Controller::resizeInterface(int by) { notify(tr("Size of the interface: %1%").arg(m_view.changeSize(by))); }

void Controller::chooseTheme(const std::string& name)
{
    m_view.setTheme(name == "light" ? Appearance::Light : name == "dark" ? Appearance::Dark : Appearance::System);
    notify((m_view.theme() == Appearance::Light      ? tr("The theme is light.")
                : m_view.theme() == Appearance::Dark ? tr("The theme is dark.")
                                                     : tr("The theme follows Windows."))
           + (m_view.highContrast() ? tr(" High contrast hides it until you turn that off.") : QString()));
}

void Controller::togglePaper()
{
    if (m_view.highContrast() || !m_view.dark()) {
        notify(tr("Only the dark theme has a choice of paper."), true);
        return;
    }
    m_view.setWhitePaper(m_view.darkPaper());
    notify(m_view.darkPaper() ? tr("The score has dark paper.") : tr("The score has white paper."));
}

void Controller::moveKeypad()
{
    if (!m_view.keypad())
        m_view.setKeypad(true);
    Q_EMIT keypadCornerWanted();
}

void Controller::toggleContrast()
{
    m_view.setHighContrast(!m_view.highContrast());
    notify(m_view.highContrast() ? tr("High contrast is on.") : tr("High contrast is off."));
}

QVariantList Controller::keypad() const
{
    if (!m_view.keypad())
        return {};
    struct Place {
        const char* key;
        int row, column, rows, columns;
    };
    static const Place places[] = {{"Num/", 0, 1, 1, 1}, {"Num*", 0, 2, 1, 1}, {"Num-", 0, 3, 1, 1}, {"Num7", 1, 0, 1, 1},
                                   {"Num8", 1, 1, 1, 1}, {"Num9", 1, 2, 1, 1}, {"Num+", 1, 3, 2, 1}, {"Num4", 2, 0, 1, 1},
                                   {"Num5", 2, 1, 1, 1}, {"Num6", 2, 2, 1, 1}, {"Num1", 3, 0, 1, 1}, {"Num2", 3, 1, 1, 1},
                                   {"Num3", 3, 2, 1, 1}, {"NumEnter", 3, 3, 2, 1}, {"Num0", 4, 0, 1, 2}, {"Num.", 4, 2, 1, 1}};
    QVariantList out;
    for (const Place& place : places) {
        int symbol = 0;
        bool on = false;
        QString label;
        QString title;
        QString other;
        if (const Binding* binding = m_input.bindingFor(place.key)) {
            const toccata::Action& action = binding->what();
            const std::string& c = action.command;
            title = QString::fromStdString(action.title);
            label = c == "app.keypadPage" ? tr("Page") : QString::fromStdString(action.hint.empty() ? action.title : action.hint);
            for (const std::string& k : m_input.keysFor(c, action.args)) {
                if (k.find("Num") == std::string::npos) {
                    other = QString::fromStdString(keysForDisplay(k));
                    break;
                }
            }
            const Face face = faceOf(action);
            symbol = face.symbol;
            on = face.on;
        }
        out.append(QVariantMap{{QStringLiteral("key"), QString::fromLatin1(place.key)},
                               {QStringLiteral("symbol"), symbol},
                               {QStringLiteral("text"), label},
                               {QStringLiteral("title"), title},
                               {QStringLiteral("other"), other},
                               {QStringLiteral("on"), on},
                               {QStringLiteral("row"), place.row},
                               {QStringLiteral("column"), place.column},
                               {QStringLiteral("rows"), place.rows},
                               {QStringLiteral("columns"), place.columns}});
    }
    return out;
}

void Controller::speak()
{
    QStringList parts;
    if (m_page == ScorePage && m_overlay == NoOverlay && !m_choice && !asking()) {
        if (m_spokenWriting != writing())
            parts.append(writing() ? tr("Write mode, %1").arg(inputText()) : tr("Edit mode"));
        m_spokenWriting = writing();
        if (!pendingText().isEmpty())
            parts.append(pendingText());
        else if (!message().isEmpty())
            parts.append(message());
        if (m_spoken != positionText())
            parts.append(positionText());
        m_spoken = positionText();
    } else if (!message().isEmpty()) {
        parts.append(message());
    }
    if (!parts.isEmpty())
        Q_EMIT announce(parts.join(QStringLiteral(". ")));
}

void Controller::cancelNewScore()
{
    m_page = m_open.empty() ? StartPage : ScorePage;
    update();
}

} // namespace toccata
