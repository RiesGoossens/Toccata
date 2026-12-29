#pragma once
#include "input/input.h"
#include "playback/player.h"

#include <QObject>
#include <QVariantList>

class QKeyEvent;

namespace toccata {

// Connects the window to the editor. Holds no musical logic of its own.
class Controller : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool writing READ writing NOTIFY changed)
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

public:
    explicit Controller(bool silent, QObject* parent = nullptr);

    bool writing() const { return m_editor.mode == Mode::Write; }
    QString inputText() const;
    QString pendingText() const { return QString::fromStdString(m_input.pendingText()); }
    QString message() const { return QString::fromStdString(m_input.message()); }
    bool messageIsError() const { return m_input.messageIsError(); }
    QString positionText() const { return QString::fromStdString(m_editor.describePosition()); }
    QVariantList hints() const;
    bool asking() const { return m_input.prompt() != PromptKind::None; }
    bool askingForStaff() const { return m_input.prompt() == PromptKind::SendTo; }
    QString question() const;
    bool playing() const { return m_player.isPlaying(); }

    // Returns false for keys that cannot be bound, such as Shift alone.
    bool handleKey(const QKeyEvent& event);

    Q_INVOKABLE void answer(const QString& text);
    Q_INVOKABLE void answerStaff(int staff);
    Q_INVOKABLE void cancelQuestion();
    // Instruments that match the text, as {name, staff}.
    Q_INVOKABLE QVariantList staffChoices(const QString& filter) const;

    const Editor& editor() const { return m_editor; }
    Moment playPosition() const { return m_player.position(); }

Q_SIGNALS:
    void changed();

protected:
    void timerEvent(QTimerEvent*) override;

private:
    void update();

    Player m_player;
    Editor m_editor;
    CommandRegistry m_commands;
    InputEngine m_input;
    int m_timer = 0;
};

} // namespace toccata
