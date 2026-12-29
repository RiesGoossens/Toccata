#include "app/controller.h"

#include "platform/keys.h"

#include "model/instruments.h"

#include <QDir>
#include <QFile>
#include <QLocale>
#include <QStandardPaths>
#include <QKeyEvent>
#include <QVariantMap>

namespace toccata {
namespace {

QByteArray resource(const QString& path)
{
    QFile file(QStringLiteral(":/resources/") + path);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("Missing resource: %s", qPrintable(path));
    return file.readAll();
}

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
    , m_editor(emptyScore(), &m_player, this)
    , m_input(m_editor, m_commands, KeyMap::fromJson(resource(QStringLiteral("keymaps/default.json")).toStdString()))
{
    m_autosaveTimer.setSingleShot(true);
    m_autosaveTimer.setInterval(2000);
    connect(&m_autosaveTimer, &QTimer::timeout, this, &Controller::autosave);
    m_saved = m_editor.score();
    refreshStart();
    if (!m_options.startScreen)
        showScore(emptyScore(), {}, true);
    if (!m_options.file.isEmpty())
        openFile(QFileInfo(m_options.file).absoluteFilePath());
}

QString Controller::documentName() const
{
    if (!m_path.isEmpty())
        return QFileInfo(m_path).completeBaseName();
    const std::string& title = m_editor.score().title;
    return title.empty() ? tr("Untitled") : QString::fromStdString(title);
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
    if (m_editor.inputDuration.dots)
        text = (m_editor.inputDuration.dots > 1 ? tr("Double-dotted ") : tr("Dotted ")) + text.toLower();
    if (m_editor.inputAccidental) {
        const int alter = *m_editor.inputAccidental;
        text += alter == 0 ? tr(", next natural")
            : alter < 0    ? (alter < -1 ? tr(", next double flat") : tr(", next flat"))
                           : (alter > 1 ? tr(", next double sharp") : tr(", next sharp"));
    }
    return text;
}

QVariantList Controller::hints() const
{
    QVariantList out;
    for (const Hint& hint : m_input.hints()) {
        QStringList keys;
        for (const std::string& key : hint.keys)
            keys.append(QString::fromStdString(key));
        out.append(QVariantMap{{QStringLiteral("keys"), keys},
                               {QStringLiteral("label"), QString::fromStdString(hint.label)}});
    }
    return out;
}

QString Controller::question() const
{
    switch (m_input.prompt()) {
    case PromptKind::GoTo: return tr("Go to bar");
    case PromptKind::SendTo: return tr("Send to instrument");
    case PromptKind::Transpose: return tr("Transpose by interval (-8 is an octave down)");
    case PromptKind::Key: return tr("Key signature (D, Bb, F#m)");
    case PromptKind::Time: return tr("Time signature (3/4, 6/8)");
    case PromptKind::None: break;
    }
    return {};
}

bool Controller::handleKey(const QKeyEvent& event)
{
    const std::string name = keyName(event);
    if (name.empty() || m_page != ScorePage)
        return false;
    if (m_choice)
        return true;
    // Holding a key repeats movement, but must not write a run of notes.
    const bool moves = name.ends_with("Left") || name.ends_with("Right") || name.ends_with("Up")
        || name.ends_with("Down") || name == "H" || name == "L";
    if (event.isAutoRepeat() && !moves)
        return true;
    m_notice.clear();
    m_input.press(name);
    update();
    return true;
}

void Controller::pressKey(const QString& name)
{
    if (m_page != ScorePage || m_choice)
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

void Controller::answerStaff(int staff)
{
    m_input.chooseSendTarget(staff);
    update();
}

void Controller::cancelQuestion()
{
    m_input.cancelPrompt();
    update();
}

QVariantList Controller::staffChoices(const QString& filter) const
{
    QVariantList out;
    for (int staff : sendTargets(m_editor, filter.trimmed().toStdString())) {
        out.append(QVariantMap{
            {QStringLiteral("name"), QString::fromStdString(m_editor.score().staffName(staff))},
            {QStringLiteral("staff"), staff}});
    }
    return out;
}

void Controller::update()
{
    if (playing() && !m_timer)
        m_timer = startTimer(50);
    if (hasUnsavedChanges() && !m_autosaveTimer.isActive()
        && !(m_autosaved && m_autosaved->isSameVersion(m_editor.score())))
        m_autosaveTimer.start();
    Q_EMIT changed();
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
    return m_hasScore && !(m_saved && m_saved->isSameVersion(m_editor.score()));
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
    if (m_path.isEmpty())
        chooseFile(true, next);
    else
        saveTo(m_path, next);
}

void Controller::chooseFile(bool saving, const Action& next)
{
    m_dialogSaves = saving;
    m_afterDialog = next;
    if (m_options.chooseFile) {
        const QString path = m_options.chooseFile(saving);
        if (path.isEmpty())
            fileCancelled();
        else
            fileChosen(QUrl::fromLocalFile(path));
        return;
    }
    QString folder = m_path.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                                      : QFileInfo(m_path).path();
    if (saving) {
        QString name = documentName();
        for (QChar& c : name) {
            if (QStringLiteral("<>:\"/\\|?*").contains(c) || c < u' ')
                c = u'_';
        }
        folder += u'/' + name + QStringLiteral(".toccata");
    }
    Q_EMIT fileWanted(saving, QUrl::fromLocalFile(folder));
}

void Controller::fileChosen(const QUrl& file)
{
    const Action next = std::exchange(m_afterDialog, {});
    const QString path = file.toLocalFile();
    if (m_dialogSaves)
        saveTo(path, next);
    else
        openFile(path);
    update();
}

void Controller::fileCancelled()
{
    m_afterDialog = {};
    update();
}

void Controller::saveTo(const QString& path, const Action& next)
{
    const Score score = m_editor.score();
    if (const QString error = Documents::save(path, score); !error.isEmpty()) {
        notify(error, true);
        return;
    }
    m_path = path;
    m_saved = score;
    m_autosaveTimer.stop();
    m_autosaved.reset();
    m_documents.clearRecovery();
    m_documents.addRecent(path);
    notify(tr("Saved %1.").arg(QFileInfo(path).fileName()));
    if (next)
        next();
}

bool Controller::openFile(const QString& path)
{
    Score score;
    if (const QString error = Documents::load(path, score); !error.isEmpty()) {
        notify(error, true);
        return false;
    }
    showScore(std::move(score), path, true);
    m_documents.addRecent(path);
    return true;
}

void Controller::recover(const Documents::Recovered& copy)
{
    Score score;
    if (const QString error = Documents::load(copy.file, score); !error.isEmpty()) {
        notify(error, true);
        return;
    }
    showScore(std::move(score), copy.original, false);
    // The old copy goes only once this session has its own.
    autosave();
    if (m_autosaved) {
        Documents::discard(copy);
        notify(tr("Recovered. Press Ctrl+S to save it."));
    }
}

void Controller::showScore(Score score, const QString& path, bool isSaved)
{
    m_autosaveTimer.stop();
    m_autosaved.reset();
    m_documents.clearRecovery();
    m_input.reset();
    m_notice.clear();
    m_editor.open(std::move(score));
    m_path = path;
    m_saved.reset();
    if (isSaved)
        m_saved = m_editor.score();
    m_hasScore = true;
    m_page = ScorePage;
}

void Controller::autosave()
{
    if (!hasUnsavedChanges())
        return;
    const Score score = m_editor.score();
    if (const QString error = m_documents.writeRecovery(score, m_path); !error.isEmpty()) {
        notify(tr("The recovery copy could not be written, so save your work. %1").arg(error), true);
        Q_EMIT changed();
        return;
    }
    m_autosaved = score;
}

void Controller::newScore()
{
    leaveScore([this] { m_page = NewScorePage; });
}

void Controller::open()
{
    leaveScore([this] { chooseFile(false, {}); });
}

void Controller::save()
{
    saveThen({});
}

void Controller::saveAs()
{
    chooseFile(true, {});
}

bool Controller::readyToClose()
{
    if (m_choice)
        return false;
    if (m_closing || !hasUnsavedChanges()) {
        m_autosaveTimer.stop();
        m_documents.clearRecovery(); // it may hold changes that were undone since
        return true;
    }
    leaveScore([this] {
        m_closing = true;
        m_autosaveTimer.stop();
        m_documents.clearRecovery();
        Q_EMIT closeNow();
    });
    return false;
}

void Controller::refreshStart()
{
    m_recovered = m_documents.recovered();
    m_startItems.clear();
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
        recover(m_recovered[index]);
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
    score.quartersPerMinute = tempo;
    showScore(std::move(score), {}, true);
    update();
    return {};
}

void Controller::cancelNewScore()
{
    m_page = m_hasScore ? ScorePage : StartPage;
    update();
}

} // namespace toccata
