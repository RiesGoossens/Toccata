#include "app/controller.h"

#include "platform/keys.h"

#include <QFile>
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

QByteArray& strings()
{
    static QByteArray data = resource(QStringLiteral("sounds/strings.sf3"));
    return data;
}

constexpr int startingBars = 8;

} // namespace

Controller::Controller(bool silent, QObject* parent)
    : QObject(parent)
    , m_player(std::span<const char>(strings().constData(), size_t(strings().size())), silent)
    , m_editor(makeScore({violin(), viola()}, startingBars), &m_player)
    , m_input(m_editor, m_commands, KeyMap::fromJson(resource(QStringLiteral("keymaps/default.json")).toStdString()))
{
}

QString Controller::inputText() const
{
    static const char* const names[] = {"Whole", "Half", "Quarter", "8th", "16th", "32nd", "64th"};
    QString text = QString::fromLatin1(names[int(m_editor.inputDuration.value)]);
    if (m_editor.inputDuration.dots)
        text = tr("Dotted ") + text.toLower();
    if (m_editor.inputAccidental) {
        const int alter = *m_editor.inputAccidental;
        text += alter < 0 ? tr(", next flat") : alter > 0 ? tr(", next sharp") : tr(", next natural");
    }
    return text;
}

QVariantList Controller::hints() const
{
    QVariantList out;
    for (const Hint& hint : m_input.hints()) {
        out.append(QVariantMap{{QStringLiteral("keys"), QString::fromStdString(hint.keys)},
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
    case PromptKind::None: break;
    }
    return {};
}

bool Controller::handleKey(const QKeyEvent& event)
{
    const std::string name = keyName(event);
    if (name.empty())
        return false;
    // Holding a key repeats movement, but must not write a run of notes.
    const bool moves = name.ends_with("Left") || name.ends_with("Right") || name.ends_with("Up")
        || name.ends_with("Down") || name == "H" || name == "L";
    if (event.isAutoRepeat() && !moves)
        return true;
    m_input.press(name);
    update();
    return true;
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
            {QStringLiteral("name"), QString::fromStdString(m_editor.score().staves[staff]->instrument.name)},
            {QStringLiteral("staff"), staff}});
    }
    return out;
}

void Controller::update()
{
    if (playing() && !m_timer)
        m_timer = startTimer(50);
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

} // namespace toccata
