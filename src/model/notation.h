#pragma once
#include "model/score.h"

// Markings on top of the notes: lyrics, chord symbols, dynamics. And moving music to another key.

namespace toccata {

// "Glo-ri-a in" as "Glo-", "ri-", "a", "in". An underscore is a syllable of its own, and "~" an empty one.
std::vector<std::string> syllablesOf(const std::string& text);
// The lyric from a note up to the first note without one, as it is typed.
std::string lyricsFrom(const Score& score, int staff, int voice, Moment at, int verse = 0);

// The notes that take a syllable, from `at` on: not the later ones of a tie.
std::vector<Moment> sungNotes(const Score& score, int staff, int voice, Moment at, size_t most);

struct LyricsWritten {
    Score score;
    int left = 0; // syllables for which there was no note
};
// Gives each note from `at` on a syllable, but not rests or the later notes of a tie. What is left of
// the lyric that lyricsFrom() returned is removed.
LyricsWritten withLyrics(const Score& score, int staff, int voice, Moment at, const std::vector<std::string>& syllables,
                         int verse = 0);

// Fingerings from "1 2 _ 1+3": one for each note from `at` on, "_" for a note without one. Notes that
// were reached by fingeringsFrom() but not by the text lose theirs. nullopt if it is not 0 to 5, p, i, m, a or T.
std::optional<LyricsWritten> withFingerings(const Score& score, int staff, int voice, Moment at, const std::string& text);
std::string fingeringsFrom(const Score& score, int staff, int voice, Moment at);

// Grace notes from "D5 E5", as written; notes joined by + sound together. Without an octave, each goes
// near the note after it, and without a sharp, flat or n (natural) it follows the key. One is short,
// with a slash; several are not. nullopt if a word is not a note, or too high or too low.
std::optional<std::vector<Grace>> gracesFromText(const Score& score, int staff, int voice, Moment at, const std::string& text);
// The reverse, for the note at a moment.
std::string gracesAt(const Score& score, int staff, int voice, Moment at);
// Gives the note at a moment these grace notes instead of its old ones.
Score withGraces(const Score& score, int staff, int voice, Moment at, std::vector<Grace> graces);

// "bbm7/ab" as "Bbm7/Ab". nullopt if it does not start with a note name; "N.C." is allowed.
std::optional<std::string> chordFromText(const std::string& text);
std::string transposeChord(const std::string& chord, int steps, int semitones);
// As the player of a staff reads it, and back to concert pitch.
std::string writtenChord(const Score& score, int staff, int bar, const std::string& chord);
std::string soundingChord(const Score& score, int staff, int bar, const std::string& chord);
// Where the next chord symbol goes when they are typed one after the other.
Moment nextBeat(const Score& score, Moment at);
std::string chordAt(const Score& score, int staff, Moment at);
// Writes chord symbols from "Am D7 | G . C": one for each beat, "." for a beat without one and "|" to
// go to the next bar; "~" removes the one there. An empty text removes the one at `at`. nullopt if one is not a chord.
std::optional<Score> withChords(const Score& score, int staff, Moment at, const std::string& text);

// "ppp" to "fff", from soft to loud.
const std::vector<std::string>& dynamicLevels();
// Writes a dynamic at a moment, or removes it if the text is empty or already there.
Score withDynamic(const Score& score, int staff, Moment at, const std::string& text);
// Writes a crescendo or diminuendo, or removes it if the same one is there.
Score withHairpin(const Score& score, int staff, Moment start, Moment end, Mark::Kind kind);

// Writes an 8va line ("8va", "8vb", "15ma", "15mb") or a pedal ("") in place of those it would overlap,
// or removes it if the same one is there. The notes keep their sound.
Score withLine(const Score& score, int staff, Moment start, Moment end, Mark::Kind kind, const std::string& text);

// A text above one staff, at a moment in the bar. An empty one is removed.
Score withText(const Score& score, int staff, Moment at, const std::string& text);
std::string textAt(const Score& score, int staff, Moment at);

struct KeyChange {
    Score score;
    bool keyChanged = false; // the key signature too, because the range has whole bars of every staff
};
// Moves music to another key by the shortest way, with its chord symbols.
KeyChange transposeToKey(const Score& score, const Range& range, int fifths);

// The first and last staff of the instrument that a staff belongs to.
std::pair<int, int> stavesOfPart(const Score& score, int staff);
// The score of one instrument alone, as its player reads it.
Score partOf(const Score& score, Id part);
// Adds an instrument below the one at `staff`, or removes it, or moves it past its neighbour.
// Several of a kind are numbered again.
Score withInstrument(const Score& score, int staff, const Instrument& instrument);
Score withoutInstrument(const Score& score, int staff);
Score withInstrumentMoved(const Score& score, int staff, int by);

} // namespace toccata
