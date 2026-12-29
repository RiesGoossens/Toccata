#include "helpers.h"
#include "playback/synth.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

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
}

TEST_CASE("Notes are timed by the tempo, and tied notes sound once")
{
    Session s;
    s.editor.doc.score.quartersPerMinute = 60;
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

TEST_CASE("The violin and viola sounds are heard at the right time")
{
    const std::string font = readFile(TOCCATA_RESOURCES "/sounds/strings.sf3");
    Session s;
    s.editor.doc.score.quartersPerMinute = 60;
    s.keys("I 5 R C");
    for (int staff = 0; staff < 2; ++staff) {
        Sequence q = makeSequence(s.editor.score());
        for (PlayedNote& note : q.notes)
            note.staff = staff;
        Synth synth(std::span(font.data(), font.size()));
        synth.start(std::move(q), 0);
        std::vector<float> samples(size_t(Synth::sampleRate) * 2 * 4);
        for (size_t done = 0; done < samples.size(); done += 1024)
            synth.render(samples.data() + done, int(std::min<size_t>(1024, samples.size() - done) / 2));
        INFO("staff " << staff);
        CHECK(loudness(samples, 0, 0.95) < 1e-4);
        CHECK(loudness(samples, 1.2, 1.9) > 0.005);
        CHECK(loudness(samples, 3.5, 4) < loudness(samples, 1.2, 1.9) / 10);
        CHECK(synth.finished());
        for (float sample : samples)
            REQUIRE(std::abs(sample) <= 1.0f);
    }
}
