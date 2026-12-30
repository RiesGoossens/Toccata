#pragma once
#include "model/score.h"

// Markings on top of the notes: lyrics, chord symbols, dynamics. And moving music to another key.

namespace toccata {

// "Glo-ri-a in" as "Glo-", "ri-", "a", "in". An underscore is a syllable of its own.
std::vector<std::string> syllablesOf(const std::string& text);
// The lyric from a note up to the first note without one, as it is typed.
std::string lyricsFrom(const Score& score, int staff, int voice, Moment at);

struct LyricsWritten {
    Score score;
    int left = 0; // syllables for which there was no note
};
// Gives each note from `at` on a syllable, but not rests or the later notes of a tie. What is left of
// the lyric that lyricsFrom() returned is removed.
LyricsWritten withLyrics(const Score& score, int staff, int voice, Moment at, const std::vector<std::string>& syllables);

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
std::string chordAt(const Score& score, int staff, Moment at);
// Writes chord symbols from "Am D7 | G . C": one for each beat, "." for a beat without one and "|" to
// go to the next bar. An empty text removes the one at `at`. nullopt if one is not a chord.
std::optional<Score> withChords(const Score& score, int staff, Moment at, const std::string& text);

// "ppp" to "fff", from soft to loud.
const std::vector<std::string>& dynamicLevels();
// Writes a dynamic at a moment, or removes it if the text is empty or already there.
Score withDynamic(const Score& score, int staff, Moment at, const std::string& text);
// Writes a crescendo or diminuendo, or removes it if the same one is there.
Score withHairpin(const Score& score, int staff, Moment start, Moment end, Mark::Kind kind);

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
