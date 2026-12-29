#include "helpers.h"
#include "model/edit.h"
#include "model/instruments.h"
#include "model/notation.h"
#include "playback/synth.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <set>

using namespace toccata;
using Catch::Approx;

namespace {
double loudness(const std::vector<float>& samples, double from, double to)
{
    double sum = 0;
    const size_t a = size_t(from * Synth::sampleRate) * 2;
    const size_t b = size_t(to * Synth::sampleRate) * 2;
    for (size_t i = a; i < b; ++i)
        sum += double(samples[i]) * samples[i];
    return std::sqrt(sum / double(b - a));
}
std::string readSound(int program)
{
    return readFile(TOCCATA_RESOURCES "/sounds/gm" + std::to_string(program) + ".sf3");
}
}

TEST_CASE("Notes are timed by the tempo, and tied notes sound once")
{
    Session s;
    s.editor.doc.score.barInfo[0].tempo = 60;
    s.keys("I 5 C D 6 E 6 . F 6 G");
    const Sequence q = makeSequence(s.editor.score());
    REQUIRE(q.notes.size() == 5);
    CHECK(q.notes[1].start == Approx(1));
    CHECK(q.notes[2].end == Approx(4));
    CHECK(q.notes[4].start == Approx(7));
    CHECK(q.notes[4].end == Approx(9));
    CHECK(q.length == Approx(9));
    CHECK(q.programs == std::vector<int>{40, 41});
    CHECK(q.momentAt(5) == Moment{1, {1, 4}});
}

TEST_CASE("Playing from the middle leaves out earlier notes")
{
    Session s;
    s.keys("I 7 C D E");
    CHECK(makeSequence(s.editor.score(), {1, 0}).notes.size() == 2);
}

TEST_CASE("Every instrument is heard at the right time")
{
    std::set<int> programs;
    for (const Instrument& instrument : allInstruments()) {
        if (!programs.insert(instrument.midiProgram).second)
            continue; // the voices share a sound
        INFO(instrument.name);
        Score score = makeScore({instrument}, 1);
        score.barInfo[0].tempo = 60;
        const int middle = score.sounding(0, 0, Pitch::fromDiatonic(middleLine(instrument.clef))).diatonic();
        score = writeEvent(score, 0, 0, {0, {1, 4}}, {1, 4}, {{Pitch::fromDiatonic(middle), false}});
        Synth synth(readSound);
        synth.start(makeSequence(score), 0);
        std::vector<float> samples(size_t(Synth::sampleRate) * 2 * 5);
        for (size_t done = 0; done < samples.size(); done += 1024)
            synth.render(samples.data() + done, int(std::min<size_t>(1024, samples.size() - done) / 2));
        CHECK(loudness(samples, 0, 0.95) < 1e-4);
        CHECK(loudness(samples, 1.2, 1.9) > 0.005);
        CHECK(loudness(samples, 4, 5) < loudness(samples, 1.2, 1.9) / 10);
        CHECK(synth.finished());
        for (float sample : samples)
            REQUIRE(std::abs(sample) <= 1.0f);
    }
}

TEST_CASE("Every instrument can play softly and loudly")
{
    std::set<int> programs;
    for (const Instrument& instrument : allInstruments()) {
        if (!programs.insert(instrument.midiProgram).second)
            continue;
        INFO(instrument.name);
        Score score = makeScore({instrument}, 3);
        score.barInfo[0].tempo = 240;
        const Pitch middle = score.sounding(0, 0, Pitch::fromDiatonic(middleLine(instrument.clef)));
        for (int bar = 0; bar < 3; ++bar) {
            score = writeEvent(score, 0, 0, {bar, 0}, {1, 2}, {{middle, false}});
            score = withDynamic(score, 0, {bar, 0}, bar == 0 ? "ppp" : bar == 1 ? "mp" : "fff");
        }
        Synth synth(readSound);
        synth.start(makeSequence(score), 0);
        std::vector<float> samples(size_t(Synth::sampleRate) * 2 * 3);
        synth.render(samples.data(), int(samples.size() / 2));
        const double quiet = loudness(samples, 0.1, 0.4);
        const double middling = loudness(samples, 1.1, 1.4);
        const double loud = loudness(samples, 2.1, 2.4);
        CHECK(quiet > 0.0005);
        CHECK(middling > quiet * 1.5);
        CHECK(loud > middling * 1.5);
    }
}

TEST_CASE("Tempo changes, triplets and rests between voices are timed")
{
    Session s;
    s.editor.doc.score.barInfo[0].tempo = 60;
    s.editor.doc.score.barInfo[1].tempo = 120;
    s.keys("I Ctrl+3 5 C D E Ctrl+3 6 F 7 G Alt+2 6 A");
    const Sequence q = makeSequence(s.editor.score());
    REQUIRE(q.notes.size() >= 6);
    CHECK(q.notes[1].start == Approx(2.0 / 3));
    CHECK(q.notes[3].start == Approx(2));
    CHECK(q.barStart[1] == Approx(4));
    CHECK(q.barStart[2] == Approx(6));
}

TEST_CASE("Dynamics, hairpins and articulations are played")
{
    Session s;
    s.keys("I 5 C D E F C D E F C D E F Esc B B B ; 3 W ; C W ; 6 B B L ; S L ; A");
    const Sequence q = makeSequence(s.editor.score());
    REQUIRE(q.notes.size() == 12);
    CHECK(q.notes[0].loudness < 0.5f);
    CHECK(q.notes[2].loudness > q.notes[0].loudness); // the accent
    for (int i = 5; i < 8; ++i)
        CHECK(q.notes[i].loudness > q.notes[i - 1].loudness);
    CHECK(q.notes[8].loudness > q.notes[7].loudness);
    CHECK(q.notes[1].end - q.notes[1].start == Approx((q.notes[0].end - q.notes[0].start) / 2));

    // A sudden accent is for one note only.
    s.keys("H ; 9");
    const Sequence after = makeSequence(s.editor.score());
    CHECK(after.notes[1].loudness > 0.8f);
    CHECK(after.notes[3].loudness < 0.5f);
}

TEST_CASE("Many instruments together do not overload the sound")
{
    std::vector<Instrument> all = allInstruments();
    Score score = makeScore(all, 1);
    for (int staff = 0; staff < score.staffCount(); ++staff) {
        const Instrument& i = score.staves[staff]->instrument;
        const int middle = score.sounding(staff, 0, Pitch::fromDiatonic(middleLine(i.clef))).diatonic();
        score = writeEvent(score, staff, 0, {0, 0}, {1, 1},
                           {{Pitch::fromDiatonic(middle)}, {Pitch::fromDiatonic(middle + 2)}, {Pitch::fromDiatonic(middle + 4)}});
    }
    Synth synth(readSound);
    synth.start(makeSequence(score), 0);
    std::vector<float> samples(size_t(Synth::sampleRate) * 2 * 2);
    synth.render(samples.data(), int(samples.size() / 2));
    for (float sample : samples)
        REQUIRE(std::abs(sample) <= 1.0f);
}

TEST_CASE("A missing sound is an error, not a crash")
{
    Session s;
    s.keys("I C");
    Synth synth([](int) { return std::string(); });
    CHECK_THROWS_AS(synth.start(makeSequence(s.editor.score()), 0), std::runtime_error);
}
