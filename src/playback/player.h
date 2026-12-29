#pragma once
#include "commands/editor.h"
#include "playback/synth.h"

#include <atomic>

namespace toccata {

// Plays scores on the computer's sound output.
class Player : public Transport {
public:
    // `silent` runs in real time without a sound device, for tests.
    Player(std::span<const char> soundFont, bool silent);
    ~Player() override;

    std::string play(const Score& score, Moment from) override;
    void stop() override;
    bool isPlaying() const override;

    // The moment being heard now.
    Moment position() const;

private:
    struct Device;

    Synth m_synth;
    std::unique_ptr<Device> m_device; // opened on first use
    bool m_silent;
    Sequence m_sequence;
    std::atomic<double> m_seconds = 0;
    std::atomic<bool> m_finished = true;
};

} // namespace toccata
