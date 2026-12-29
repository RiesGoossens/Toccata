#pragma once
#include "playback/sequence.h"

#include <functional>
#include <map>
#include <memory>
#include <string>

struct tsf;

namespace toccata {

// Finds the SoundFont file with a MIDI program's sound.
using SoundSource = std::function<std::string(int program)>;

// Plays a Sequence with SoundFonts, one block of samples at a time.
class Synth {
public:
    static constexpr int sampleRate = 44100;

    explicit Synth(SoundSource source);
    ~Synth();

    // Loads the sounds that the sequence needs and lets go of the others. Throws std::runtime_error
    // if a sound cannot be read.
    void start(Sequence sequence, double fromSeconds);
    // Fills interleaved stereo samples. Must not run at the same time as start().
    void render(float* samples, int frames);

    double position() const { return m_position; } // seconds
    bool finished() const;                         // the last note has ended and faded out

private:
    struct Change {
        double time;
        bool on;
        tsf* sound;
        int channel;
        int key;
        float loudness;
    };
    using Sound = std::unique_ptr<tsf, void (*)(tsf*)>;

    SoundSource m_source;
    std::map<int, Sound> m_sounds; // by MIDI program
    std::vector<Change> m_changes;
    size_t m_next = 0;
    double m_position = 0;
    double m_end = 0;
};

} // namespace toccata
