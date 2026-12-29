#pragma once
#include "playback/sequence.h"

#include <memory>
#include <span>

struct tsf;

namespace toccata {

// Plays a Sequence with a SoundFont, one block of samples at a time.
class Synth {
public:
    static constexpr int sampleRate = 44100;

    explicit Synth(std::span<const char> soundFont); // throws std::runtime_error if it cannot be read
    ~Synth();

    void start(Sequence sequence, double fromSeconds);
    // Fills interleaved stereo samples. Must not run at the same time as start().
    void render(float* samples, int frames);

    double position() const { return m_position; } // seconds
    bool finished() const;                         // the last note has ended and faded out

private:
    struct Change {
        double time;
        bool on;
        int staff;
        int key;
    };

    std::unique_ptr<tsf, void (*)(tsf*)> m_tsf;
    std::vector<Change> m_changes;
    size_t m_next = 0;
    double m_position = 0;
    double m_end = 0;
};

} // namespace toccata
