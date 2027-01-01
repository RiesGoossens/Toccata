#include "input/scoretext.h"

#include "model/edit.h"
#include "model/notation.h"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace toccata {

std::optional<ScoreText> ScoreText::begin(const Editor& editor, PromptKind kind, const Args& args)
{
    using P = PromptKind;
    ScoreText out;
    out.m_kind = kind;
    out.m_score = editor.score();
    out.m_voice = editor.doc.voice;
    if (out.isHeading()) {
        out.m_places = {Moment{}};
        out.m_words = {promptStart(editor, kind)};
        out.m_old = out.m_words;
        return out;
    }
    if (kind != P::Tempo && kind != P::Text && kind != P::BarText && !out.hasWords())
        return std::nullopt;
    const Range range = rangeForMarks(editor);
    const Moment at = range.start;
    const Score& score = editor.score();
    if (at.bar >= score.barCount())
        return std::nullopt;
    out.m_staff = editor.doc.selection ? range.staff : editor.doc.staff;
    if (!out.hasWords()) {
        out.m_places = {kind == P::Text ? at : Moment{at.bar, 0}};
        out.m_words = {promptStart(editor, kind)};
    } else if (kind == P::Chords) {
        for (Moment m = at; m.bar < score.barCount(); m = nextBeat(score, m)) {
            out.m_places.push_back(m);
            out.m_words.push_back(writtenChord(score, out.m_staff, m.bar, chordAt(score, out.m_staff, m)));
        }
    } else {
        out.m_verse = std::clamp(args.number("verse").value_or(1) - 1, 0, mostVerses - 1);
        out.m_places = sungNotes(score, out.m_staff, out.m_voice, at, SIZE_MAX);
        for (const Moment& m : out.m_places) {
            const Event* event = eventAt(score, out.m_staff, out.m_voice, m);
            out.m_words.push_back(kind == P::Lyrics ? event->lyricOf(out.m_verse) : event->fingering);
        }
    }
    if (out.m_places.empty())
        return std::nullopt;
    out.m_old = out.m_words;
    return out;
}

std::string ScoreText::word() const
{
    const std::string& word = m_words[m_now];
    return m_kind == PromptKind::Lyrics && word.size() > 1 && word.back() == '-' ? word.substr(0, word.size() - 1) : word;
}

void ScoreText::step()
{
    if (m_kind == PromptKind::Chords && m_words[m_now] == ".")
        m_words[m_now] = m_now < m_old.size() ? m_old[m_now] : ""; // leaves it as it was
    if (m_kind == PromptKind::Fingering && m_words[m_now] == "_")
        m_words[m_now].clear();
    if (++m_now == m_words.size())
        m_words.emplace_back();
}

bool ScoreText::type(const std::string& text)
{
    if (!hasWords()) {
        m_words[m_now] = text;
        return false;
    }
    if (text == word())
        return false;
    const auto barOf = [&](size_t i) { return i < m_places.size() ? m_places[i].bar : m_score.barCount(); };
    const bool lyrics = m_kind == PromptKind::Lyrics;
    bool moved = false;
    std::string now;
    const auto finish = [&](const std::string& word) {
        // A space after a word that did not change leaves its hyphen.
        if (word != this->word() || !lyrics)
            m_words[m_now] = word;
        step();
        now.clear();
        moved = true;
    };
    char before = 0;
    for (const char c : text) {
        const bool space = c == ' ' || c == '\t' || c == '\n' || c == '\r';
        const bool twice = space && (m_skipSpace || before == ' ');
        before = space ? ' ' : c;
        if (space && now.empty() && twice) {
            m_skipSpace = false;
            continue;
        }
        m_skipSpace = false;
        const bool skipBarline = std::exchange(m_skipBarline, false);
        if (space) {
            const int bar = barOf(m_now);
            finish(now);
            m_skipBarline = m_kind == PromptKind::Chords && barOf(m_now) > bar;
        } else if (lyrics && c == '-') {
            if (!now.empty()) {
                finish(now + '-');
                m_skipSpace = true;
            }
        } else if (lyrics && c == '_') {
            if (!now.empty())
                finish(now);
            finish("_");
            m_skipSpace = true;
        } else if (m_kind == PromptKind::Chords && c == '|') {
            if (skipBarline && now.empty()) {
                m_skipSpace = true;
                continue;
            }
            const int bar = barOf(m_now);
            if (now.empty())
                now = word();
            do {
                finish(now.empty() ? word() : now);
            } while (barOf(m_now) == bar && m_now < m_places.size());
            m_skipSpace = true;
        } else {
            now += c;
        }
    }
    if (!moved || !now.empty())
        m_words[m_now] = now;
    return moved || text != word();
}

bool ScoreText::move(int by)
{
    if (!hasWords() || (by < 0 && m_now == 0) || (by > 0 && m_now + 1 >= m_places.size()))
        return false;
    m_skipSpace = m_skipBarline = false;
    if (by > 0) {
        step();
        return true;
    }
    if (m_now >= m_places.size() && m_now + 1 == m_words.size())
        m_words.pop_back();
    --m_now;
    return true;
}

std::string ScoreText::textOf(const std::vector<std::string>& words) const
{
    if (!hasWords())
        return words[0];
    std::string out;
    size_t end = words.size();
    if (m_kind == PromptKind::Chords) {
        // Only what changed, so that the other chord symbols keep their height.
        while (end > 1 && (end <= m_old.size() ? words[end - 1] == m_old[end - 1] : words[end - 1].empty()))
            --end;
    } else {
        while (end > 0 && words[end - 1].empty())
            --end;
    }
    for (size_t i = 0; i < end; ++i) {
        std::string word = words[i];
        if (m_kind == PromptKind::Chords) {
            if (i < m_old.size() && word == m_old[i])
                word = ".";
            else if (word.empty())
                word = "~";
            else if (i < m_places.size())
                word = soundingChord(m_score, m_staff, m_places[i].bar, chordFromText(word).value_or(word));
        } else if (word.empty()) {
            word = m_kind == PromptKind::Lyrics ? "~" : "_";
        }
        out += (out.empty() ? "" : " ") + word;
    }
    return out;
}

std::string ScoreText::text() const { return textOf(m_words); }

std::string ScoreText::textWithoutWord() const
{
    std::vector<std::string> words = m_words;
    words[m_now] = m_now < m_old.size() ? m_old[m_now] : "";
    return textOf(words);
}

MarkRef ScoreText::mark() const
{
    const Moment at = m_places[std::min(m_now, m_places.size() - 1)];
    switch (m_kind) {
    case PromptKind::Lyrics: return {MarkRef::Lyric, m_staff, m_voice, at, unsigned(m_verse)};
    case PromptKind::Fingering: return {MarkRef::Fingering, m_staff, m_voice, at};
    case PromptKind::Chords: return {MarkRef::Chord, m_staff, 0, at};
    case PromptKind::Text: return {MarkRef::Text, m_staff, 0, at};
    case PromptKind::BarText: return {MarkRef::BarText, 0, 0, at};
    default: return {MarkRef::Tempo, 0, 0, at};
    }
}

} // namespace toccata
