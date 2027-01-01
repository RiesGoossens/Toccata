#pragma once
#include "commands/commands.h"

namespace toccata {

// A text that is typed in the score itself: one text, or a word for each note or beat. Nothing changes in
// the score until it is done.
class ScoreText {
public:
    // nullopt for a question that has its own window, and if there is no place for the text.
    static std::optional<ScoreText> begin(const Editor& editor, PromptKind kind, const Args& args);

    // What the text field shows. Without the hyphen at the end of a syllable.
    std::string word() const;
    // The text field has this text now. At a space, a hyphen or a barline it goes on to the next word, and
    // returns true: the field then has to show word() again.
    bool type(const std::string& text);
    // To the next word or the one before. Returns false if there is none.
    bool move(int by);

    // For the command that writes it, as it is now.
    std::string text() const;
    // The same without the word that is being typed, which may not make sense yet.
    std::string textWithoutWord() const;
    bool changed() const { return m_words != m_old; }

    PromptKind kind() const { return m_kind; }
    // Where it goes; not for a title or a composer.
    bool isHeading() const { return m_kind == PromptKind::Title || m_kind == PromptKind::Composer; }
    MarkRef mark() const;
    // How many words there are after the last note.
    int pastEnd() const { return std::max(0, int(m_now) - int(m_places.size()) + 1); }
    bool hasVerses() const { return m_kind == PromptKind::Lyrics; }
    int verse() const { return m_verse; }

private:
    bool hasWords() const { return m_kind == PromptKind::Lyrics || m_kind == PromptKind::Chords || m_kind == PromptKind::Fingering; }
    void step();
    std::string textOf(const std::vector<std::string>& words) const;

    PromptKind m_kind = PromptKind::None;
    Score m_score;
    int m_staff = 0;
    int m_voice = 0;
    int m_verse = 0;
    std::vector<Moment> m_places;
    std::vector<std::string> m_words; // at least one for each place
    std::vector<std::string> m_old;
    size_t m_now = 0;
    bool m_skipSpace = false; // after something else that went on to the next word
    bool m_skipBarline = false; // the one that a space went over
};

} // namespace toccata
